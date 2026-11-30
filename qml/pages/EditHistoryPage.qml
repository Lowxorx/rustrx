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
import Rustrx 1.0
import Sailfish.Silica 1.0
import "../components"
import "../markup.js" as Markup

// An edited message's versions, newest first, the message as sent last,
// each under its day and time as the chat writes them (the core's
// edit_history: the edits come from the server, the timeline keeps only
// the latest). Opened from the message's menu, "Edit history".
Page {
    id: page

    property string eventId
    property var versions: []
    property bool loaded
    // older edits than the core asks for were left out
    property bool more
    property string failure

    Connections {
        target: rustrx
        onEditHistory: if (eventId === page.eventId) { page.versions = versions; page.more = more; page.loaded = true }
        onErrorOccurred: if (cmd === "edit_history") page.failure = app.friendlyError(cmd, message)
    }

    SilicaListView {
        id: list
        anchors.fill: parent
        model: page.versions
        currentIndex: -1

        //% "Edit history"
        header: PageHeader { title: qsTrId("rustrx-he-edit-history") }

        delegate: Item {
            readonly property var v: modelData
            width: list.width
            height: column.height + 2 * Theme.paddingMedium

            Column {
                id: column
                x: Theme.horizontalPageMargin
                y: Theme.paddingMedium
                width: parent.width - 2 * x

                Label {
                    width: parent.width
                    truncationMode: TruncationMode.Fade
                    font.pixelSize: Theme.fontSizeSmall
                    color: Theme.secondaryColor
                    text: app.dayLabel(v.ts) + " · " + rustrx.formatTime(v.ts)
                }
                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    font.italic: v.utd === true
                    color: v.utd === true ? Theme.secondaryColor : Theme.primaryColor
                    text: v.utd === true ? qsTrId("rustrx-la-utd")
                                         : rustrx.emojify(Markup.escaped(v.body || "").replace(/\n/g, "<br>"),
                                                          Math.round(font.pixelSize * Tunables.emojiScaleList))
                }
            }
        }

        footer: Column {
            width: list.width
            Note {
                visible: page.more
                kind: "footnote"
                //: edit history: the message has more edits than the page lists
                //% "Older edits are left out."
                text: qsTrId("rustrx-la-edit-history-more")
            }
            // in words and in the error colour, as on the source page
            Note {
                kind: "error"
                text: page.failure
            }
        }

        BusyIndicator {
            anchors.centerIn: parent
            size: BusyIndicatorSize.Large
            running: !page.loaded && page.failure.length === 0
            visible: running
        }

        VerticalScrollDecorator { }
    }
}
