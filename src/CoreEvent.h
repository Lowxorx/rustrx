// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef RUSTRX_COREEVENT_H
#define RUSTRX_COREEVENT_H

#include <QByteArray>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

// The core's events arrive in Rustrx::eventCallback, C++ called from Rust
// frames on the core's threads (and on the caller's own thread for an
// answer inside rustrx_command_to).
namespace CoreEvent {

// The event's JSON as a map. Empty when it is no JSON object, with a
// warning that gives its size: Qt 5.6 takes at most 128 MiB in a
// document, and a bigger one vanished without a word (audit FFI-10).
inline QVariantMap parsed(const QByteArray &raw)
{
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isObject()) {
        qWarning().nospace() << "core: an event that does not parse dropped, " << raw.size() << " bytes";
        return QVariantMap();
    }
    return doc.object().toVariantMap();
}

// `f` with nothing thrown out of it: an exception (std::bad_alloc on a
// huge event) unwinding through the Rust frames below is undefined
// behaviour (audit FFI-12). False when `f` threw; the event is dropped.
template <typename F>
inline bool guarded(F f) noexcept
{
    try {
        f();
        return true;
    } catch (...) {
    }
    try {
        qWarning("core: an event dropped, its handling threw");
    } catch (...) {
    }
    return false;
}

}

#endif
