// SPDX-License-Identifier: GPL-3.0-or-later
// Presence.h: the dots on direct chats' pictures and a person's page.
#include "Presence.h"

#include <QSignalSpy>
#include <QtTest>

namespace {
QVariantMap ev(const QString &user, const QString &state, const QVariant &msg = QVariant(), bool fetched = false,
               const QVariant &ago = QVariant())
{
    return { { "ev", "presence" }, { "user_id", user }, { "presence", state }, { "status_msg", msg },
             { "fetched", fetched }, { "last_active_ago", ago } };
}
}

class TestPresence : public QObject
{
    Q_OBJECT
private slots:
    // Planted-bug: state() returns "offline" (a dot for everyone offline),
    // or passes an unknown state through.
    void statesForTheDot()
    {
        Presence p;
        p.take(ev("@a:x", "online"));
        p.take(ev("@b:x", "unavailable", "at lunch"));
        p.take(ev("@c:x", "offline", "gone"));
        p.take(ev("@d:x", "org.example.busy"));
        QCOMPARE(p.state("@a:x"), QStringLiteral("online"));
        QCOMPARE(p.state("@b:x"), QStringLiteral("unavailable"));
        QCOMPARE(p.state("@c:x"), QString());
        QCOMPARE(p.state("@d:x"), QString());
        QCOMPARE(p.state("@nobody:x"), QString());
        // the status message stays with an offline person
        QCOMPARE(p.of("@c:x").value("status_msg").toString(), QStringLiteral("gone"));
        QCOMPARE(p.of("@d:x").value("presence").toString(), QStringLiteral("offline"));
        QVERIFY(p.of("@nobody:x").isEmpty());
    }

    // A fetched state (sliding sync: nothing updates it) goes stale, the
    // sync's does not.
    // Planted-bug: the age check ignores "fetched" (the classic sync's dots
    // would go out after five minutes).
    void fetchedGoesStale()
    {
        Presence p;
        p.take(ev("@live:x", "online"));
        p.take(ev("@asked:x", "online", "hi", true, 60000));
        QCOMPARE(p.state("@asked:x"), QStringLiteral("online"));
        QVERIFY(p.of("@asked:x").value("last_active_ms").toLongLong() >= 60000);
        p.age(Presence::kFetchedForMs + 1);
        QCOMPARE(p.state("@asked:x"), QString());
        QCOMPARE(p.state("@live:x"), QStringLiteral("online"));
        QCOMPARE(p.of("@asked:x").value("status_msg").toString(), QStringLiteral("hi"));
        QVERIFY(p.of("@asked:x").value("last_active_ms").toLongLong() >= 60000 + Presence::kFetchedForMs);
        QCOMPARE(p.of("@live:x").value("last_active_ms").toLongLong(), qint64(-1));
        // asked again: fresh
        p.take(ev("@asked:x", "unavailable", QVariant(), true));
        QCOMPARE(p.state("@asked:x"), QStringLiteral("unavailable"));
    }

    // A burst (the classic sync's first answer) is one change.
    // Planted-bug: emit changed() in take().
    void burstIsOneChange()
    {
        Presence p;
        QSignalSpy spy(&p, &Presence::changed);
        for (int i = 0; i < 200; ++i)
            p.take(ev(QStringLiteral("@u%1:x").arg(i), "online"));
        QCOMPARE(spy.count(), 0);
        QVERIFY(spy.wait(Presence::kSettleMs * 8));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(p.version(), 1);
        p.take(ev("", "online"));
        QVERIFY(!spy.wait(Presence::kSettleMs * 2));
    }
};

QTEST_GUILESS_MAIN(TestPresence)
#include "tst_presence.moc"
