// SPDX-License-Identifier: GPL-3.0-or-later
// src/CoreEvent.h: the core's events as Rustrx::eventCallback takes them.
// An event that does not parse says so (audit FFI-10); nothing thrown
// leaves the callback into the Rust frames below it (audit FFI-12).
//
// Each test names the bug it exists to catch ("Planted-bug:"); it was
// trusted only after failing against that bug planted on purpose.
#include <QtTest>
#include <new>
#include <stdexcept>
#include "CoreEvent.h"

class TestCoreEvent : public QObject
{
    Q_OBJECT

private slots:
    void anObjectParses()
    {
        const QVariantMap ev = CoreEvent::parsed(QByteArray("{\"ev\":\"rooms\",\"n\":2}"));
        QCOMPARE(ev.value("ev").toString(), QStringLiteral("rooms"));
        QCOMPARE(ev.value("n").toInt(), 2);
    }

    // Planted-bug: the early return without the warning (as before).
    void anEventThatDoesNotParseIsLogged_data()
    {
        QTest::addColumn<QByteArray>("raw");
        QTest::newRow("cut short") << QByteArray("{\"ev\":\"rooms\",\"rooms\":[");
        QTest::newRow("not an object") << QByteArray("[1,2]");
        QTest::newRow("empty") << QByteArray();
    }
    void anEventThatDoesNotParseIsLogged()
    {
        QFETCH(QByteArray, raw);
        QTest::ignoreMessage(QtWarningMsg, qPrintable(QStringLiteral("core: an event that does not parse dropped, %1 bytes").arg(raw.size())));
        QVERIFY(CoreEvent::parsed(raw).isEmpty());
    }

    // Planted-bug: guarded without its try (the throw reaches the test
    // and fails it; in the app it would unwind through Rust frames).
    void nothingThrownLeaves()
    {
        bool ran = false;
        QVERIFY(CoreEvent::guarded([&]() { ran = true; }));
        QVERIFY(ran);
        QTest::ignoreMessage(QtWarningMsg, "core: an event dropped, its handling threw");
        QVERIFY(!CoreEvent::guarded([]() { throw std::bad_alloc(); }));
        QTest::ignoreMessage(QtWarningMsg, "core: an event dropped, its handling threw");
        QVERIFY(!CoreEvent::guarded([]() { throw 42; }));
    }
};

QTEST_GUILESS_MAIN(TestCoreEvent)
#include "tst_coreevent.moc"
