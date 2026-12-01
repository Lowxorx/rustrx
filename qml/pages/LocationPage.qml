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
import QtPositioning 5.2
import Sailfish.Silica 1.0
import "../components"

// Where one is, as a message (m.location): the phone's position while this
// page is open, its coordinates and accuracy, then Send. No map: the QML
// engines have no network, and tiles fetched from a map server would tell
// it the place. The Location permission (the .desktop file) lets the
// sandbox reach the positioning service.
ShortPage {
    id: page

    property string roomId

    readonly property bool fixed: source.position.latitudeValid && source.position.longitudeValid
    readonly property real latitude: fixed ? source.position.coordinate.latitude : 0
    readonly property real longitude: fixed ? source.position.coordinate.longitude : 0
    readonly property real accuracy: fixed && source.position.horizontalAccuracyValid ? source.position.horizontalAccuracy : -1
    // positioning switched off in Settings, or refused
    readonly property bool unavailable: !source.valid || source.sourceError === PositionSource.AccessError
                                        || source.sourceError === PositionSource.ClosedError

    PositionSource {
        id: source
        // only while the page is in front: the position is read nowhere else
        active: page.status === PageStatus.Active || page.status === PageStatus.Activating
        updateInterval: 1000
        preferredPositioningMethods: PositionSource.AllPositioningMethods
    }

    function send() {
        rustrx.command({ cmd: "send_location", room_id: page.roomId,
                         latitude: page.latitude, longitude: page.longitude,
                         accuracy: page.accuracy > 0 ? page.accuracy : undefined, body: "" })
        pageStack.pop()
    }

    //: page title: sending where you are now into the chat
    //% "Send your location"
    title: qsTrId("rustrx-he-send-location")

    body: [
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            source: "image://theme/icon-m-location"
        },
        Note {
            kind: "intro"
            horizontalAlignment: Text.AlignHCenter
            // six decimals, as sent
            text: page.fixed ? page.latitude.toFixed(6) + ", " + page.longitude.toFixed(6) : ""
        },
        Note {
            kind: "status"
            horizontalAlignment: Text.AlignHCenter
            text: page.fixed
                  ? (page.accuracy > 0
                     //: %1 metres: how close the position is
                     //% "Accurate to %1 m"
                     ? qsTrId("rustrx-la-location-accuracy").arg(Math.round(page.accuracy))
                     : "")
                  : page.unavailable
                    //% "Positioning is off. Switch it on in the phone's Settings, Location."
                    ? qsTrId("rustrx-la-location-off")
                    //% "Finding your location"
                    : qsTrId("rustrx-la-location-finding")
        },
        BusyIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            size: BusyIndicatorSize.Medium
            running: !page.fixed && !page.unavailable
            visible: running
        }
    ]
    buttons: [
        PageButton {
            text: qsTrId("rustrx-bt-send")
            button.enabled: page.fixed
            onClicked: page.send()
        }
    ]
}
