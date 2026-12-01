// SPDX-License-Identifier: GPL-3.0-or-later
.pragma library

// The link a message's preview card is for (Settings > Privacy > Link
// previews): the first web link of the message as the chat draws it (the
// html roles, every link an <a href="...">, "&" written "&amp;"), not a
// matrix.to link (a mention, a room, a message) nor a spoiler's; "" for none.
function firstLink(html) {
    var re = /<a href="([^"]*)">/g
    var text = String(html || "")
    var m
    while ((m = re.exec(text)) !== null) {
        var href = m[1].replace(/&amp;/g, "&")
        if (!/^https?:\/\/[^\/?#\s]+/i.test(href)) continue
        if (/^https?:\/\/matrix\.to([\/?#]|$)/i.test(href)) continue
        return href
    }
    return ""
}
