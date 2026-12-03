import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    property var controls: [
        { "id": "movement", "label": "WASD", "x": 0.15, "y": 0.78, "w": 0.22, "h": 0.22, "type": "D-pad", "keys": "W A S D" },
        { "id": "jump", "label": "Jump", "x": 0.82, "y": 0.84, "w": 0.09, "h": 0.09, "type": "Tap", "keys": "SPACE" },
        { "id": "fire", "label": "Fire", "x": 0.90, "y": 0.60, "w": 0.08, "h": 0.08, "type": "Fire", "keys": "MOUSE LEFT" },
        { "id": "aim", "label": "Aim", "x": 0.78, "y": 0.35, "w": 0.08, "h": 0.08, "type": "Aim", "keys": "MOUSE RIGHT" },
        { "id": "crouch", "label": "Crouch", "x": 0.88, "y": 0.74, "w": 0.08, "h": 0.08, "type": "Tap", "keys": "CTRL" },
        { "id": "sprint", "label": "Sprint", "x": 0.70, "y": 0.72, "w": 0.08, "h": 0.08, "type": "Tap", "keys": "SHIFT" },
        { "id": "reload", "label": "Reload", "x": 0.70, "y": 0.60, "w": 0.08, "h": 0.08, "type": "Tap", "keys": "R" }
    ]

    property string selectedId: "movement"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: 18

        RowLayout {
            Layout.fillWidth: true

            ColumnLayout {
                spacing: 4
                Layout.fillWidth: true

                Text {
                    text: "Keymapping"
                    color: Theme.textPrimary
                    font.pixelSize: 26
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                Text {
                    text: "Drag controls onto the screen. Coordinates are stored normalized, so profiles survive resolution changes."
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
            }

            Rectangle {
                implicitWidth: 128
                implicitHeight: 36
                radius: 9
                color: Theme.accentSoft
                border.color: Qt.rgba(0.49, 0.36, 1.0, 0.5)
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: "Save profile"
                    color: Theme.accent
                    font.pixelSize: 12
                    font.family: Theme.fontFamily
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 14

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Theme.radius
                color: Theme.surface
                border.color: Theme.border
                border.width: 1

                Rectangle {
                    id: screenArea
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 36, (parent.height - 36) * 16 / 9)
                    height: width * 9 / 16
                    radius: 10
                    clip: true

                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#16324A" }
                        GradientStop { position: 1.0; color: "#0A1622" }
                    }

                    Text {
                        anchors.centerIn: parent
                        text: "Live game screen appears in Milestone 4"
                        color: Qt.rgba(1, 1, 1, 0.28)
                        font.pixelSize: 13
                        font.family: Theme.fontFamily
                    }

                    Repeater {
                        model: page.controls

                        delegate: Rectangle {
                            id: node

                            required property var modelData

                            width: Math.max(46, screenArea.width * node.modelData.w)
                            height: width
                            radius: width / 2
                            x: screenArea.width * node.modelData.x - width / 2
                            y: screenArea.height * node.modelData.y - height / 2
                            color: page.selectedId === node.modelData.id
                                   ? Qt.rgba(0.49, 0.36, 1.0, 0.8)
                                   : Qt.rgba(0.09, 0.12, 0.18, 0.78)
                            border.width: 1.5
                            border.color: page.selectedId === node.modelData.id
                                          ? "#B8A6FF"
                                          : Qt.rgba(0.49, 0.36, 1.0, 0.45)

                            Text {
                                anchors.centerIn: parent
                                text: node.modelData.label
                                color: "#F2F4FA"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                            }

                            MouseArea {
                                id: dragArea
                                anchors.fill: parent
                                cursorShape: Qt.OpenHandCursor

                                property real pressX: 0
                                property real pressY: 0
                                property real originX: 0
                                property real originY: 0

                                onPressed: function(mouse) {
                                    dragArea.pressX = mouse.x
                                    dragArea.pressY = mouse.y
                                    dragArea.originX = node.x
                                    dragArea.originY = node.y
                                    page.selectedId = node.modelData.id
                                }

                                onPositionChanged: function(mouse) {
                                    node.x = Math.max(0, Math.min(screenArea.width - node.width,
                                                                  dragArea.originX + (mouse.x - dragArea.pressX)))
                                    node.y = Math.max(0, Math.min(screenArea.height - node.height,
                                                                  dragArea.originY + (mouse.y - dragArea.pressY)))
                                }
                            }
                        }
                    }
                }
            }

            Card {
                Layout.preferredWidth: 300
                Layout.fillHeight: true

                Text {
                    text: "Controls"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                Repeater {
                    model: page.controls

                    delegate: Rectangle {
                        id: controlRow

                        required property var modelData

                        Layout.fillWidth: true
                        implicitHeight: 44
                        radius: Theme.radiusSmall
                        color: page.selectedId === controlRow.modelData.id
                               ? Theme.accentSoft
                               : "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10

                            Text {
                                text: controlRow.modelData.label
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.family: Theme.fontFamily
                                Layout.fillWidth: true
                            }

                            Text {
                                text: controlRow.modelData.keys
                                color: Theme.textMuted
                                font.pixelSize: 11
                                font.family: Theme.fontFamily
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.selectedId = controlRow.modelData.id
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "Shooting mode"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "F1 / ESC"
                        color: Theme.cyan
                        font.pixelSize: 11
                        font.family: Theme.fontFamily
                    }
                }

                Text {
                    text: "Conflict detection and profile import/export are implemented in the core library; wiring them to this editor is part of Milestone 4."
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }
}
