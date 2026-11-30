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
import "../menu-order.js" as MenuOrder

// A message's entries that are not in its menu, behind "More…" there:
// those below "More…" in the user's order (Settings > App > Behaviour,
// menu-order.js) and those the menu had no room for. It works from a copy
// of the message (MessageDelegate.moreInfo()), not the row: new messages
// can scroll the row away while this page is open. Copying comes back to
// the chat; the source, the text selection and a thread take this page's
// place; reporting and removing count down here first.
Page {
    id: page

    property var info: ({})
    // the entries here, in order (menu-order.js keys)
    property var keys: []
    // the message's row while the list keeps it (null once it is gone)
    property Item row

    MessageActions { id: actions }
    RemorsePopup { id: remorse }

    // Reply, Quote, Edit and Save belong to the chat: back there, then done by
    // the chat page (the row may be gone)
    function backToChat(key) {
        var info = page.info, row = page.row, chat = pageStack.previousPage(page)
        pageStack.pop()
        if (key === "save" && row) row.saveMedia()
        else if (chat && chat.messageAction) chat.messageAction(key, info)
    }

    function run(key, emote) {
        var info = page.info
        if (key === "reply" || key === "quote" || key === "edit" || key === "save") {
            backToChat(key)
        } else if (key === "thread") {
            pageStack.replace(Qt.resolvedUrl("ThreadPage.qml"),
                              { roomId: info.roomId, roomName: info.roomName, rootId: info.eventId, compose: true })
        } else if (key === "remove" && !info.removeOther) {
            var room = info.roomId, id = info.eventId, core = rustrx
            //% "Removing"
            remorse.execute(qsTrId("rustrx-re-removing"), function () {
                core.command({ cmd: "redact", room_id: room, event_id: id })
                pageStack.pop()
            })
        } else {
            actions.run(key, info, emote, page)
        }
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column
            width: parent.width

            PageHeader {
                title: page.info.sender || ""
                // the message's first line
                description: String(page.info.body || "").split("\n")[0]
            }

            Repeater {
                model: MenuOrder.lines(page.keys, page.info.emotes || [])
                ActionLine {
                    text: actions.text(modelData.key, page.info, modelData.emote)
                    onClicked: page.run(modelData.key, modelData.emote)
                }
            }
        }

        VerticalScrollDecorator {}
    }
}
