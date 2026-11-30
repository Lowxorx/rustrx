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
import QtQuick 2.6
import Sailfish.Silica 1.0
import "../components"
import "../transcript.js" as Transcript

// Export chat (the room page's line): the open room's loaded messages as
// the "Select text" transcript makes them, into a new text file in
// Documents (the core's export_chat). Only what the chat has loaded goes:
// the dialog says so, and from when, unless the chat is loaded back to
// its start. Laid out as the distributor question (DistributorDialog).
ShortDialog {
    id: dialog

    property string roomName
    // the chat is loaded back to the room's start
    property bool atStart
    // the oldest loaded message's time (0: none)
    property real oldest

    canAccept: oldest > 0
    Component.onCompleted: {
        for (var row = rustrx.timeline.count - 1; row >= 0; row--) {
            var m = rustrx.timeline.get(row)
            if (m.kind === "event" && m.ts > 0) { oldest = m.ts; break }
        }
    }

    onAccepted: {
        // the timeline is newest first; the transcript reads oldest first
        var items = []
        for (var row = rustrx.timeline.count - 1; row >= 0; row--) items.push(rustrx.timeline.get(row))
        rustrx.command({ cmd: "export_chat", folder: StandardPaths.documents, room_name: roomName,
                         day: Transcript.day(Date.now()), text: Transcript.build(items).text })
    }

    //: the accept button of the dialog that exports a chat as a text file
    //% "Export"
    acceptText: qsTrId("rustrx-he-export-chat-accept")

    body: [
        Label {
            x: Theme.horizontalPageMargin
            width: parent.width - 2 * x
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontSizeLarge
            color: Theme.highlightColor
            text: qsTrId("rustrx-bt-export-chat")
        },
        Label {
            x: Theme.horizontalPageMargin
            width: parent.width - 2 * x
            wrapMode: Text.Wrap
            color: Theme.highlightColor
            text: dialog.atStart
                  //: export chat: the chat is loaded back to its first message
                  //% "The whole chat is loaded and goes into the file, as plain text in Documents."
                  ? qsTrId("rustrx-la-export-chat-whole")
                  //: export chat: %1 the day of the oldest loaded message, as the locale writes a long date
                  //% "Only the messages loaded in the chat go into the file, from %1 on, as plain text in Documents. For older ones, scroll back in the chat first."
                  : qsTrId("rustrx-la-export-chat-loaded").arg(dialog.oldest > 0 ? rustrx.formatDate(dialog.oldest) : "")
        }
    ]
}
