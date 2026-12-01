// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef RUSTRX_PRESENCE_H
#define RUSTRX_PRESENCE_H

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

// Others' presence and status messages ("presence" events of every
// account), for the dots on direct chats' pictures and a person's page
// (rustrx.presence). The classic sync sends each change; sliding sync none,
// so there a presence was asked for (fetched) and goes stale: a fetched
// state counts for kFetchedForMs, the time a server takes to turn a quiet
// "online" into "unavailable", after that its dot goes (the status message
// stays). A burst of events (a classic sync's first answer) is one change.
class Presence : public QObject
{
    Q_OBJECT
    // bumped after changes: a binding that reads it asks state() again
    Q_PROPERTY(int version READ version NOTIFY changed)
public:
    static const qint64 kFetchedForMs = 5 * 60 * 1000;
    static const int kSettleMs = 250;

    explicit Presence(QObject *parent = nullptr)
        : QObject(parent)
    {
        m_clock.start();
        m_settle.setSingleShot(true);
        m_settle.setInterval(kSettleMs);
        connect(&m_settle, &QTimer::timeout, this, [this]() {
            ++m_version;
            emit changed();
        });
    }

    int version() const { return m_version; }

    // a "presence" event
    void take(const QVariantMap &ev)
    {
        const QString user = ev.value(QStringLiteral("user_id")).toString();
        if (user.isEmpty())
            return;
        Entry e;
        const QString state = ev.value(QStringLiteral("presence")).toString();
        e.state = state == QLatin1String("online") || state == QLatin1String("unavailable") ? state : QStringLiteral("offline");
        e.statusMsg = ev.value(QStringLiteral("status_msg")).toString();
        e.fetched = ev.value(QStringLiteral("fetched")).toBool();
        e.at = m_clock.elapsed();
        const QVariant ago = ev.value(QStringLiteral("last_active_ago"));
        e.knownActive = ago.isValid() && !ago.isNull();
        e.lastActive = e.knownActive ? e.at - ago.toLongLong() : 0;
        e.currentlyActive = ev.value(QStringLiteral("currently_active")).toBool();
        m_entries.insert(user, e);
        if (!m_settle.isActive())
            m_settle.start();
    }

    // "online", "unavailable", or "" (offline, unknown, or a fetched state
    // grown stale): what the dot shows
    Q_INVOKABLE QString state(const QString &userId) const
    {
        const auto it = m_entries.constFind(userId);
        if (it == m_entries.constEnd() || it->state == QLatin1String("offline"))
            return QString();
        if (it->fetched && m_clock.elapsed() - it->at > kFetchedForMs)
            return QString();
        return it->state;
    }

    // everything known of one person: presence, status_msg, last_active_ms
    // (ms ago, -1 unknown), currently_active, fetched; empty when nothing
    Q_INVOKABLE QVariantMap of(const QString &userId) const
    {
        const auto it = m_entries.constFind(userId);
        if (it == m_entries.constEnd())
            return QVariantMap();
        const qint64 now = m_clock.elapsed();
        return { { QStringLiteral("presence"), it->state },
                 { QStringLiteral("status_msg"), it->statusMsg },
                 { QStringLiteral("last_active_ms"), it->knownActive ? now - it->lastActive : qint64(-1) },
                 { QStringLiteral("currently_active"), it->currentlyActive },
                 { QStringLiteral("fetched"), it->fetched } };
    }

    // for the tests: everything known came ms earlier
    void age(qint64 ms)
    {
        for (auto &e : m_entries) {
            e.at -= ms;
            e.lastActive -= ms;
        }
    }

signals:
    void changed();

private:
    struct Entry {
        QString state;
        QString statusMsg;
        bool fetched = false;
        bool currentlyActive = false;
        bool knownActive = false;
        qint64 at = 0;          // m_clock when it came
        qint64 lastActive = 0;  // m_clock at the last activity, where known
    };
    QHash<QString, Entry> m_entries;
    QElapsedTimer m_clock;
    QTimer m_settle;
    int m_version = 0;
};

#endif
