// SPDX-License-Identifier: GPL-3.0-or-later
.pragma library

// Several messages chosen at once (SelectPage): which rows can be chosen,
// what the choice allows, and its order. An item is a timeline row as the
// model gives it (type, event_id, is_own, body, send_state).

// what the core's forward refuses, and the rows that are no message
var unforwardable = ["poll", "utd", "redacted", "call", "unknown", "membership", "state", "verification"]

// a sent message of the chat: not a date, a line about the room, a
// removed one or one still on its way
function selectable(m) {
    if (!m || m.kind !== "event" || !m.event_id) return false
    if (m.send_state === "failed" || m.send_state === "sending") return false
    var t = m.type || "text"
    return t !== "membership" && t !== "state" && t !== "redacted"
}

// what the chosen ones allow together: Forward when every one can be
// forwarded, Delete when every one is one's own, Copy text when any has
// text
function allowed(items) {
    var out = { forward: items.length > 0, remove: items.length > 0, copy: false }
    for (var i = 0; i < items.length; i++) {
        var m = items[i]
        if (unforwardable.indexOf(m.type || "text") >= 0) out.forward = false
        if (m.is_own !== true) out.remove = false
        if (String(m.body || "").length) out.copy = true
    }
    return out
}

// the chosen event ids in the chat's order, oldest first (rowOf: the
// model's row, higher is older; -1 for one no longer loaded, left out)
function ordered(ids, rowOf) {
    var rows = []
    for (var i = 0; i < ids.length; i++) {
        var r = rowOf(ids[i])
        if (r >= 0) rows.push({ id: ids[i], row: r })
    }
    rows.sort(function (a, b) { return b.row - a.row })
    return rows.map(function (x) { return x.id })
}
