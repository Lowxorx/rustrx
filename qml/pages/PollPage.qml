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

// A new poll in the room: a question, two answers and more on request (up
// to 20, empty ones left out), one answer or several per person, the votes
// shown while it is open or only once it has ended. Create sends it
// (poll_start) and goes back to the chat, where it shows as any poll.
Page {
    id: page

    property string roomId
    property string roomName
    // the answers' texts, one field each
    ListModel { id: answers }
    property int filled
    readonly property int maxAnswers: 20

    Component.onCompleted: { answers.append({ text: "" }); answers.append({ text: "" }) }

    function recount() {
        var n = 0
        for (var i = 0; i < answers.count; i++)
            if (answers.get(i).text.trim().length) ++n
        filled = n
    }
    readonly property bool ready: questionField.text.trim().length > 0 && filled >= 2

    function create() {
        var list = []
        for (var i = 0; i < answers.count; i++)
            if (answers.get(i).text.trim().length) list.push(answers.get(i).text.trim())
        rustrx.command({ cmd: "poll_start", room_id: roomId, question: questionField.text.trim(), answers: list,
                         multiple: multipleSwitch.checked, disclosed: disclosedSwitch.checked })
        // back to the chat, where it comes in
        var room = pageStack.find(function (p) { return p.objectName === "room" && p.roomId === page.roomId })
        if (room) pageStack.pop(room)
        else pageStack.pop()
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height

        Column {
            id: column
            width: parent.width

            PageHeader {
                //: header of the page that makes a new poll
                //% "New poll"
                title: qsTrId("rustrx-he-new-poll")
                description: page.roomName
            }

            TextField {
                id: questionField
                width: parent.width
                //: new poll: the field for the poll's question
                //% "Question"
                label: qsTrId("rustrx-la-poll-question")
                placeholderText: label
                focus: true
                EnterKey.iconSource: "image://theme/icon-m-enter-next"
                EnterKey.onClicked: if (answerFields.count) answerFields.itemAt(0).forceActiveFocus()
            }

            Repeater {
                id: answerFields
                model: answers
                TextField {
                    width: column.width
                    //: %1 the answer's number in the poll
                    //% "Answer %1"
                    label: qsTrId("rustrx-la-poll-answer").arg(index + 1)
                    placeholderText: label
                    text: model.text
                    onTextChanged: if (text !== model.text) { answers.setProperty(index, "text", text); page.recount() }
                    EnterKey.iconSource: index + 1 < answerFields.count ? "image://theme/icon-m-enter-next" : "image://theme/icon-m-enter-close"
                    EnterKey.onClicked: {
                        if (index + 1 < answerFields.count) answerFields.itemAt(index + 1).forceActiveFocus()
                        else focus = false
                    }
                }
            }

            PageButton {
                visible: answers.count < page.maxAnswers
                //: new poll: one more answer field (up to 20)
                //% "Add an answer"
                text: qsTrId("rustrx-bt-poll-add-answer")
                onClicked: {
                    answers.append({ text: "" })
                    answerFields.itemAt(answers.count - 1).forceActiveFocus()
                }
            }

            TextSwitch {
                id: multipleSwitch
                //: new poll: people may choose several answers instead of one
                //% "Multiple choice"
                text: qsTrId("rustrx-sw-poll-multiple")
                //: new poll, under Multiple choice
                //% "Each person may choose several answers."
                description: qsTrId("rustrx-la-poll-multiple-hint")
            }

            TextSwitch {
                id: disclosedSwitch
                checked: true
                //: new poll: everyone sees the votes before the poll ends
                //% "Show the votes while it is open"
                text: qsTrId("rustrx-sw-poll-disclosed")
                //: new poll, under Show the votes while it is open
                //% "Off: the votes show once you end the poll."
                description: qsTrId("rustrx-la-poll-disclosed-hint")
            }

            PageButton {
                enabled: page.ready
                text: qsTrId("rustrx-bt-create")
                onClicked: page.create()
            }
        }
    }
}
