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
import Sailfish.Gallery 1.0

// The square of a picture that becomes a custom emoji: the system's crop
// dialog as the avatar picker has it (Sailfish.Gallery's ImageEditDialog,
// square only); it writes the square to `target` once it is off screen
// and says `edited`. app.makeEmoji makes it, or goes without it where the
// module is missing (then the middle square is taken).
ImageEditDialog {
    cropOnly: true
    aspectRatio: 1.0
    aspectRatioType: "square"
    //: title of the crop view: the square that becomes a custom emoji
    //% "Crop emoji"
    title: qsTrId("rustrx-he-crop-emoji")
}
