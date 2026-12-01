// SPDX-License-Identifier: GPL-3.0-or-later
.pragma library

// Text from other people (names, topics, message bodies) going into a
// StyledText label: escaped, so it shows as written and cannot add a tag,
// a link or a remote picture.
function escaped(text) {
    return String(text || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
}

// A place's coordinates as its row shows them, from its geo: URI (RFC 5870)
// as written: "51.198100, 6.685040". Empty when the URI is not one; the row
// then shows the event's text.
function placeText(uri) {
    var m = /^geo:(-?\d+(?:\.\d+)?),(-?\d+(?:\.\d+)?)(?:[,;]|$)/i.exec(String(uri || ""))
    return m ? m[1] + ", " + m[2] : ""
}
