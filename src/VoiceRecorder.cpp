/*
 * Copyright (C) 2026 - Timo Könnecke <github.com/moWerk>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "VoiceRecorder.h"
#include "GstGuard.h"
#include "Keys.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>

namespace {
const int kBytesPerSample = 2; // S16LE, one channel
QString rawCaps()
{
    return QStringLiteral("audio/x-raw,format=S16LE,rate=%1,channels=1,layout=interleaved").arg(Keys::kVoiceSampleRate);
}
}

VoiceRecorder::VoiceRecorder(QObject *parent)
    : QObject(parent)
    // the microphone as QtMultimedia's camerabin opened it for the voice
    // messages before (its Sailfish build names this capture source)
    , m_source(QStringLiteral("pulsesrc stream-properties=\"props,audio.source=camcorder\""))
    , m_samples(0)
{
    m_tick.setInterval(100);
    connect(&m_tick, &QTimer::timeout, this, &VoiceRecorder::durationChanged);
    // the encoder's end comes in milliseconds; a file that never got it
    // is sent as far as it was written rather than leave the page waiting
    m_finishTimeout.setSingleShot(true);
    m_finishTimeout.setInterval(3000);
    connect(&m_finishTimeout, &QTimer::timeout, this, [this]() {
        qWarning() << "voice: no end of stream, sent as written";
        done();
    });
}

VoiceRecorder::~VoiceRecorder()
{
    teardown();
}

qint64 VoiceRecorder::duration() const
{
    return m_samples.load() * 1000 / Keys::kVoiceSampleRate;
}

void VoiceRecorder::setState(State s)
{
    m_state = s;
    if (s == Recording)
        m_tick.start();
    else
        m_tick.stop();
    emit stateChanged();
    emit durationChanged();
}

// made on first use: setting up GStreamer at start-up stalled the app
// before its window appeared
void VoiceRecorder::start()
{
    if (m_state != Idle)
        return;
    GstGuard::start();
    const QString dir = m_dir.isEmpty()
            ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QLatin1Char('/') + QLatin1String(Keys::kVoiceDir)
            : m_dir;
    QDir().mkpath(dir);
    // the user's only (audit SEC14): filesink makes the file with the umask
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    m_path = dir + "/voice-" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".ogg";
    m_error.clear();
    m_samples.store(0);

    GError *err = nullptr;
    // opusenc as it comes, in Ogg; no tags beyond the encoder's vendor line
    m_encode = gst_parse_launch(QStringLiteral("appsrc name=in format=time caps=%1 ! opusenc ! oggmux ! filesink name=out")
                                .arg(rawCaps()).toUtf8().constData(), &err);
    if (m_encode)
        gst_object_ref_sink(m_encode);
    if (!err) {
        m_capture = gst_parse_launch(QStringLiteral("%1 ! audioconvert ! audioresample ! %2 ! appsink name=sink sync=false")
                                     .arg(m_source, rawCaps()).toUtf8().constData(), &err);
        if (m_capture)
            gst_object_ref_sink(m_capture);
    }
    if (err) {
        const QString message = QString::fromUtf8(err->message);
        g_error_free(err);
        fail(message);
        return;
    }
    m_appsrc = gst_bin_get_by_name(GST_BIN(m_encode), "in");
    GstElement *out = gst_bin_get_by_name(GST_BIN(m_encode), "out");
    g_object_set(out, "location", QFile::encodeName(m_path).constData(), nullptr);
    gst_object_unref(out);
    GstElement *sink = gst_bin_get_by_name(GST_BIN(m_capture), "sink");
    g_object_set(sink, "emit-signals", TRUE, nullptr);
    g_signal_connect(sink, "new-sample", G_CALLBACK(&VoiceRecorder::onSample), this);
    gst_object_unref(sink);

    // the bus runs on the main loop (Qt's glib dispatcher)
    GstBus *bus = gst_pipeline_get_bus(GST_PIPELINE(m_encode));
    m_encodeWatch = gst_bus_add_watch(bus, &VoiceRecorder::onBus, this);
    gst_object_unref(bus);
    bus = gst_pipeline_get_bus(GST_PIPELINE(m_capture));
    m_captureWatch = gst_bus_add_watch(bus, &VoiceRecorder::onBus, this);
    gst_object_unref(bus);

    if (gst_element_set_state(m_encode, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE
            || gst_element_set_state(m_capture, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        fail(QString());
        return;
    }
    setState(Recording);
}

// on the capture's streaming thread: the heard samples go on to the
// encoder with times counted from the samples before them, never the
// clock's, so the time spent paused is not in the file
GstFlowReturn VoiceRecorder::onSample(GstElement *sink, gpointer self)
{
    VoiceRecorder *r = static_cast<VoiceRecorder *>(self);
    GstSample *sample = gst_app_sink_pull_sample(GST_APP_SINK(sink));
    if (!sample)
        return GST_FLOW_EOS;
    GstBuffer *in = gst_sample_get_buffer(sample);
    const gsize bytes = in ? gst_buffer_get_size(in) : 0;
    const qint64 n = qint64(bytes / kBytesPerSample);
    if (n <= 0) {
        gst_sample_unref(sample);
        return GST_FLOW_OK;
    }
    GstBuffer *buf = gst_buffer_copy(in);
    gst_sample_unref(sample);
    const qint64 before = r->m_samples.fetchAndAddOrdered(n);
    GST_BUFFER_PTS(buf) = gst_util_uint64_scale(before, GST_SECOND, Keys::kVoiceSampleRate);
    GST_BUFFER_DURATION(buf) = gst_util_uint64_scale(n, GST_SECOND, Keys::kVoiceSampleRate);
    GST_BUFFER_DTS(buf) = GST_CLOCK_TIME_NONE;
    GST_BUFFER_FLAG_UNSET(buf, GST_BUFFER_FLAG_DISCONT);
    gst_app_src_push_buffer(GST_APP_SRC(r->m_appsrc), buf);
    return GST_FLOW_OK;
}

void VoiceRecorder::pause()
{
    if (m_state != Recording)
        return;
    // the microphone closed while paused; joins its streaming thread
    gst_element_set_state(m_capture, GST_STATE_NULL);
    setState(Paused);
}

void VoiceRecorder::resume()
{
    if (m_state != Paused)
        return;
    if (gst_element_set_state(m_capture, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        fail(QString());
        return;
    }
    setState(Recording);
}

void VoiceRecorder::finish()
{
    if (m_state != Recording && m_state != Paused)
        return;
    gst_element_set_state(m_capture, GST_STATE_NULL);
    gst_app_src_end_of_stream(GST_APP_SRC(m_appsrc));
    m_finishTimeout.start();
    setState(Finishing);
}

void VoiceRecorder::discard()
{
    teardown();
    if (!m_path.isEmpty())
        QFile::remove(m_path);
    m_path.clear();
    m_error.clear();
    setState(Idle);
}

gboolean VoiceRecorder::onBus(GstBus *, GstMessage *msg, gpointer self)
{
    VoiceRecorder *r = static_cast<VoiceRecorder *>(self);
    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ERROR: {
        GError *err = nullptr;
        gchar *dbg = nullptr;
        gst_message_parse_error(msg, &err, &dbg);
        qWarning() << "voice:" << (err ? err->message : "error") << (dbg ? dbg : "");
        const QString message = err ? QString::fromUtf8(err->message) : QString();
        if (err)
            g_error_free(err);
        g_free(dbg);
        // out of the bus's own callback: the pipelines go with it
        QTimer::singleShot(0, r, [r, message]() { if (r->m_state != Idle) r->fail(message); });
        break;
    }
    case GST_MESSAGE_EOS:
        if (r->m_state == Finishing && GST_MESSAGE_SRC(msg) == GST_OBJECT(r->m_encode))
            QTimer::singleShot(0, r, [r]() { if (r->m_state == Finishing) r->done(); });
        break;
    default:
        break;
    }
    return TRUE;
}

void VoiceRecorder::done()
{
    m_finishTimeout.stop();
    teardown();
    const qint64 ms = duration();
    const QString path = m_path;
    // the file is the sender's now: a later discard() must not take it
    m_path.clear();
    setState(Idle);
    emit finished(path, ms);
}

void VoiceRecorder::fail(const QString &message)
{
    teardown();
    if (!m_path.isEmpty())
        QFile::remove(m_path);
    m_path.clear();
    //: under the voice message recorder when no message came with the failure
    //% "Recording failed"
    m_error = message.isEmpty() ? qtTrId("rustrx-la-voice-failed") : message;
    setState(Idle);
}

void VoiceRecorder::teardown()
{
    m_finishTimeout.stop();
    // the capture first: its thread is the one that feeds the encoder
    if (m_capture) {
        gst_element_set_state(m_capture, GST_STATE_NULL);
        if (m_captureWatch)
            g_source_remove(m_captureWatch);
        gst_object_unref(m_capture);
        m_capture = nullptr;
    }
    m_captureWatch = 0;
    if (m_appsrc) {
        gst_object_unref(m_appsrc);
        m_appsrc = nullptr;
    }
    if (m_encode) {
        gst_element_set_state(m_encode, GST_STATE_NULL);
        if (m_encodeWatch)
            g_source_remove(m_encodeWatch);
        gst_object_unref(m_encode);
        m_encode = nullptr;
    }
    m_encodeWatch = 0;
}
