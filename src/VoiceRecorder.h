/*
 * Copyright (C) 2026 - Timo Könnecke <github.com/moWerk>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef VOICERECORDER_H
#define VOICERECORDER_H

#include <QAtomicInteger>
#include <QObject>
#include <QTimer>

#include <gst/gst.h>

// A voice message as Ogg/Opus, the format other Matrix clients send and play.
// Two pipelines: the microphone into an appsink, and an appsrc into the
// encoder and the file. Pausing stops the microphone's pipeline only; the
// encoder is fed what was heard, stamped by its sample count, so a pause
// leaves no gap in the file (QAudioRecorder's camerabin2 cannot pause).
class VoiceRecorder : public QObject
{
    Q_OBJECT
    // a recording is under way: recording, paused or being finished
    Q_PROPERTY(bool recording READ recording NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged)
    // milliseconds heard so far, the pauses not counted
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(QString path READ path NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    explicit VoiceRecorder(QObject *parent = nullptr);
    ~VoiceRecorder() override;

    bool recording() const { return m_state != Idle; }
    bool paused() const { return m_state == Paused; }
    qint64 duration() const;
    QString path() const { return m_path; }
    QString error() const { return m_error; }

    // tests: a live audiotestsrc in place of the microphone, and the folder
    void setSource(const QString &description) { m_source = description; }
    void setDirectory(const QString &dir) { m_dir = dir; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    // stops and closes the file; finished() once it is complete
    Q_INVOKABLE void finish();
    // throw the recording away
    Q_INVOKABLE void discard();

signals:
    void stateChanged();
    void durationChanged();
    void finished(const QString &path, qint64 durationMs);

private:
    enum State { Idle, Recording, Paused, Finishing };
    void setState(State s);
    void fail(const QString &message);
    void done();
    void teardown();
    static GstFlowReturn onSample(GstElement *sink, gpointer self);
    static gboolean onBus(GstBus *bus, GstMessage *msg, gpointer self);

    State m_state = Idle;
    QString m_source;
    QString m_dir;
    QString m_path;
    QString m_error;
    GstElement *m_capture = nullptr;
    GstElement *m_encode = nullptr;
    GstElement *m_appsrc = nullptr;
    guint m_captureWatch = 0;
    guint m_encodeWatch = 0;
    QAtomicInteger<qint64> m_samples;
    QTimer m_tick;
    QTimer m_finishTimeout;
};

#endif
