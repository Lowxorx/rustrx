/*
 * Copyright (C) 2026 - Timo Könnecke <github.com/moWerk>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
#include "OtherPlayers.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDebug>

static const char kPrefix[] = "org.mpris.MediaPlayer2.";
static const char kPath[] = "/org/mpris/MediaPlayer2";
static const char kPlayer[] = "org.mpris.MediaPlayer2.Player";
// a player that does not answer in this long is left as it is
static const int kTimeoutMs = 3000;

OtherPlayers::OtherPlayers(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
}

QStringList OtherPlayers::players(const QStringList &names)
{
    QStringList out;
    for (const QString &n : names)
        if (n.startsWith(QLatin1String(kPrefix)) && n.size() > int(sizeof(kPrefix)) - 1)
            out << n;
    return out;
}

// the player's PlaybackStatus, then f with it ("" when it did not answer)
template <typename F>
static void status(QDBusConnection &bus, QObject *context, const QString &name, F f)
{
    QDBusMessage get = QDBusMessage::createMethodCall(name, QLatin1String(kPath),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    get << QLatin1String(kPlayer) << QStringLiteral("PlaybackStatus");
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(get, kTimeoutMs), context);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, context, [w, f]() {
        QDBusPendingReply<QDBusVariant> r = *w;
        w->deleteLater();
        f(r.isError() ? QString() : r.value().variant().toString());
    });
}

void OtherPlayers::hold(bool on)
{
    if (on == m_holding)
        return;
    m_holding = on;
    const int generation = ++m_generation;
    if (!on) {
        const QSet<QString> paused = m_paused;
        m_paused.clear();
        for (const QString &name : paused)
            resumeIfPaused(name);
        return;
    }
    QDBusMessage list = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                                                       QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ListNames"));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(list, kTimeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, generation]() {
        QDBusPendingReply<QStringList> r = *w;
        w->deleteLater();
        if (r.isError()) {
            qInfo() << "players: no list:" << r.error().message();
            return;
        }
        for (const QString &name : players(r.value()))
            pauseIfPlaying(name, generation);
    });
}

void OtherPlayers::pauseIfPlaying(const QString &name, int generation)
{
    status(m_bus, this, name, [this, name, generation](const QString &s) {
        // the hold ended (or began anew) meanwhile: nothing to pause for
        if (generation != m_generation || !m_holding || s != QLatin1String("Playing"))
            return;
        m_paused.insert(name);
        send(name, "Pause");
        qInfo().noquote() << "players: paused" << name;
        emit acted(QStringLiteral("paused ") + name);
    });
}

void OtherPlayers::resumeIfPaused(const QString &name)
{
    status(m_bus, this, name, [this, name](const QString &s) {
        // a new hold began meanwhile: still ours, played at its end
        if (m_holding) {
            if (s == QLatin1String("Paused"))
                m_paused.insert(name);
            return;
        }
        // the user stopped or played it since
        if (s != QLatin1String("Paused"))
            return;
        send(name, "Play");
        qInfo().noquote() << "players: resumed" << name;
        emit acted(QStringLiteral("resumed ") + name);
    });
}

void OtherPlayers::send(const QString &name, const char *method)
{
    QDBusMessage m = QDBusMessage::createMethodCall(name, QLatin1String(kPath), QLatin1String(kPlayer), QLatin1String(method));
    m_bus.asyncCall(m, kTimeoutMs);
}
