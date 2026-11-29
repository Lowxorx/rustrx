// SPDX-License-Identifier: GPL-3.0-or-later
// The voice recorder's pause (VoiceRecorder.cpp): recorded from a live test
// tone, paused a second in the middle, the file is as long as what was
// heard, not as the time that passed. Planted-bug: stamp the buffers with
// their capture times instead of their sample count, and the file's length
// and the decoded samples part ways. Also: Send while paused finishes,
// Discard leaves no file, and the file carries no tags.
#include "VoiceRecorder.h"

#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <gst/app/gstappsink.h>
#include <gst/gst.h>

namespace {
// the samples the file decodes to, and the length its last page claims
struct Decoded {
    qint64 samples = 0;
    qint64 durationMs = -1;
};

Decoded decode(const QString &path)
{
    Decoded d;
    GError *err = nullptr;
    GstElement *p = gst_parse_launch(
            "filesrc name=f ! oggdemux ! opusdec ! audioconvert ! audioresample ! "
            "audio/x-raw,format=S16LE,channels=1,rate=48000 ! appsink name=s sync=false", &err);
    if (err) {
        g_error_free(err);
        return d;
    }
    GstElement *f = gst_bin_get_by_name(GST_BIN(p), "f");
    g_object_set(f, "location", QFile::encodeName(path).constData(), nullptr);
    gst_object_unref(f);
    GstElement *s = gst_bin_get_by_name(GST_BIN(p), "s");
    gst_element_set_state(p, GST_STATE_PAUSED);
    gst_element_get_state(p, nullptr, nullptr, 5 * GST_SECOND);
    gint64 dur = -1;
    if (gst_element_query_duration(p, GST_FORMAT_TIME, &dur))
        d.durationMs = dur / GST_MSECOND;
    gst_element_set_state(p, GST_STATE_PLAYING);
    while (GstSample *sample = gst_app_sink_try_pull_sample(GST_APP_SINK(s), 5 * GST_SECOND)) {
        d.samples += gst_buffer_get_size(gst_sample_get_buffer(sample)) / 2;
        gst_sample_unref(sample);
    }
    gst_object_unref(s);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
    return d;
}

// the user comments in the OpusTags header (the vendor line not counted)
int tagCount(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    const QByteArray all = f.readAll();
    const int at = all.indexOf("OpusTags");
    if (at < 0 || all.size() < at + 12)
        return -1;
    auto le32 = [&](int i) {
        return quint32(quint8(all[i])) | quint32(quint8(all[i + 1])) << 8
                | quint32(quint8(all[i + 2])) << 16 | quint32(quint8(all[i + 3])) << 24;
    };
    const int vendor = int(le32(at + 8));
    if (all.size() < at + 12 + vendor + 4)
        return -1;
    return int(le32(at + 12 + vendor));
}
}

class TestVoiceRecorder : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    void tone(VoiceRecorder &r)
    {
        r.setSource(QStringLiteral("audiotestsrc is-live=true wave=sine freq=440 volume=0.3"));
        r.setDirectory(m_dir.path());
    }

private slots:
    void initTestCase()
    {
        gst_init(nullptr, nullptr);
        QVERIFY(m_dir.isValid());
        for (const char *e : { "opusenc", "oggmux", "opusdec", "oggdemux", "audiotestsrc", "appsink" }) {
            GstElementFactory *f = gst_element_factory_find(e);
            if (!f)
                QFAIL(qPrintable(QStringLiteral("GStreamer element missing: %1").arg(e)));
            gst_object_unref(f);
        }
    }

    void pauseLeavesNoGap()
    {
        VoiceRecorder r;
        tone(r);
        QSignalSpy done(&r, &VoiceRecorder::finished);
        r.start();
        QVERIFY(r.recording());
        QVERIFY(r.error().isEmpty());
        QTest::qWait(1000);
        r.pause();
        QVERIFY(r.paused());
        const qint64 atPause = r.duration();
        QTest::qWait(1000);
        // nothing heard while paused
        QCOMPARE(r.duration(), atPause);
        r.resume();
        QVERIFY(!r.paused());
        QTest::qWait(1000);
        r.finish();
        QVERIFY(done.wait(5000));
        QVERIFY(!r.recording());
        const QString path = done.at(0).at(0).toString();
        const qint64 ms = done.at(0).at(1).toLongLong();
        QVERIFY2(ms > 1600 && ms < 2400, qPrintable(QString::number(ms)));

        const Decoded d = decode(path);
        const qint64 decodedMs = d.samples * 1000 / 48000;
        // what was heard, give or take the encoder's frame and padding
        QVERIFY2(qAbs(decodedMs - ms) < 100, qPrintable(QStringLiteral("decoded %1 ms, heard %2 ms").arg(decodedMs).arg(ms)));
        // the length the file claims is the same: the pause is not in it
        QVERIFY2(qAbs(d.durationMs - ms) < 100, qPrintable(QStringLiteral("claims %1 ms, heard %2 ms").arg(d.durationMs).arg(ms)));
        QCOMPARE(tagCount(path), 0);
    }

    void sendWhilePausedFinishes()
    {
        VoiceRecorder r;
        tone(r);
        QSignalSpy done(&r, &VoiceRecorder::finished);
        r.start();
        QTest::qWait(600);
        r.pause();
        r.finish();
        QVERIFY(done.wait(5000));
        const QString path = done.at(0).at(0).toString();
        QVERIFY(QFile::exists(path));
        const Decoded d = decode(path);
        QVERIFY2(d.samples > 48000 * 3 / 10, qPrintable(QString::number(d.samples)));
    }

    // Send at once, before the microphone gave anything: the end still
    // comes (no wait for the timeout), and the path is the sender's
    void sendAtOnceFinishes()
    {
        VoiceRecorder r;
        tone(r);
        QSignalSpy done(&r, &VoiceRecorder::finished);
        QElapsedTimer t;
        t.start();
        r.start();
        r.finish();
        QVERIFY(done.wait(5000));
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        const QString path = done.at(0).at(0).toString();
        QVERIFY(QFile::exists(path));
        QVERIFY(r.path().isEmpty());
        // a later discard (the next page left early) leaves the sent file
        r.discard();
        QVERIFY(QFile::exists(path));
    }

    void discardLeavesNothing()
    {
        VoiceRecorder r;
        tone(r);
        QSignalSpy done(&r, &VoiceRecorder::finished);
        r.start();
        const QString path = r.path();
        QTest::qWait(500);
        QVERIFY(QFile::exists(path));
        r.discard();
        QVERIFY(!r.recording());
        QVERIFY(r.path().isEmpty());
        QVERIFY(!QFile::exists(path));
        QTest::qWait(200);
        QCOMPARE(done.count(), 0);
    }

    void brokenSourceReportsAnError()
    {
        VoiceRecorder r;
        r.setSource(QStringLiteral("nosuchsourceelement"));
        r.setDirectory(m_dir.path());
        r.start();
        QVERIFY(!r.recording());
        QVERIFY(!r.error().isEmpty());
        QVERIFY(r.path().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestVoiceRecorder)
#include "tst_voicerecorder.moc"
