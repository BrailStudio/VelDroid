import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: page

    function badgeColor(status) {
        switch (status) {
        case "tested":
            return Theme.success;
        case "partially_tested":
            return Theme.warning;
        case "incompatible":
            return Theme.danger;
        default:
            return Theme.textMuted;
        }
    }

    function versionLine(game) {
        var parts = [];
        if (game.versionName && game.versionName.length > 0)
            parts.push("v" + game.versionName);
        if (game.abi && game.abi.length > 0)
            parts.push(game.abi);
        else if (game.hasNativeCode)
            parts.push("native ABI unknown");
        return parts.length > 0 ? parts.join("  ·  ") : "No native libraries";
    }

    FileDialog {
        id: apkDialog
        title: "Choose an APK to add to the library"
        nameFilters: ["Android packages (*.apk)", "All files (*)"]
        onAccepted: Library.addApk(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: 18

        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            ColumnLayout {
                spacing: 4
                Layout.fillWidth: true

                Text {
                    text: "My Games"
                    color: Theme.textPrimary
                    font.pixelSize: 26
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                Text {
                    text: "APKs you added, with the metadata inspection found and an honest compatibility status."
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                }
            }

            Rectangle {
                id: addButton

                implicitWidth: 132
                implicitHeight: 38
                radius: 10
                opacity: Library.available ? 1.0 : 0.55
                color: addMouse.containsMouse && Library.available ? Theme.accentSoft : Theme.surfaceAlt
                border.color: Library.available ? Qt.rgba(0.49, 0.36, 1.0, 0.5) : Theme.border
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: "Add APK"
                    color: Library.available ? Theme.textPrimary : Theme.textMuted
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                }

                MouseArea {
                    id: addMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Library.available ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: {
                        if (Library.available)
                            apkDialog.open();
                    }
                }
            }
        }

        Rectangle {
            visible: Library.status.length > 0
            Layout.fillWidth: true
            implicitHeight: statusText.implicitHeight + 20
            radius: Theme.radiusSmall
            color: Theme.surfaceAlt
            border.color: Theme.border
            border.width: 1

            Text {
                id: statusText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                text: Library.status
                color: Theme.textSecondary
                font.pixelSize: 12
                font.family: Theme.fontFamily
                wrapMode: Text.WordWrap
            }
        }

        Rectangle {
            visible: !Library.available
            Layout.fillWidth: true
            implicitHeight: unavailableText.implicitHeight + 20
            radius: Theme.radiusSmall
            color: Qt.rgba(0.97, 0.44, 0.44, 0.10)
            border.color: Qt.rgba(0.97, 0.44, 0.44, 0.35)
            border.width: 1

            Text {
                id: unavailableText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                text: "The game library could not be opened: " + Library.unavailableReason
                color: Theme.danger
                font.pixelSize: 12
                font.family: Theme.fontFamily
                wrapMode: Text.WordWrap
            }
        }

        Rectangle {
            visible: Library.problems.length > 0
            Layout.fillWidth: true
            implicitHeight: problemText.implicitHeight + 20
            radius: Theme.radiusSmall
            color: Qt.rgba(0.98, 0.75, 0.14, 0.10)
            border.color: Qt.rgba(0.98, 0.75, 0.14, 0.35)
            border.width: 1

            Text {
                id: problemText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                text: "These records were skipped:\n" + Library.problems.join("\n")
                color: Theme.warning
                font.pixelSize: 12
                font.family: Theme.fontFamily
                wrapMode: Text.WordWrap
            }
        }

        ListView {
            id: gameList
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Library.games.length > 0
            clip: true
            spacing: 10
            model: Library.games

            delegate: Rectangle {
                id: row
                required property var modelData

                width: ListView.view.width
                height: 92
                radius: Theme.radiusSmall
                color: Theme.surface
                border.color: Theme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 14

                    Rectangle {
                        implicitWidth: 46
                        implicitHeight: 46
                        radius: 10
                        color: Theme.accentSoft
                        border.color: Qt.rgba(0.49, 0.36, 1.0, 0.35)
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: row.modelData.name.length > 0
                                  ? row.modelData.name.charAt(0).toUpperCase()
                                  : "?"
                            color: Theme.accent
                            font.pixelSize: 18
                            font.weight: Font.Bold
                            font.family: Theme.fontFamily
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        Text {
                            Layout.fillWidth: true
                            text: row.modelData.name
                            color: Theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            font.family: Theme.fontFamily
                            elide: Text.ElideRight
                        }

                        Text {
                            Layout.fillWidth: true
                            text: row.modelData.packageId
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                            elide: Text.ElideRight
                        }

                        Text {
                            Layout.fillWidth: true
                            text: page.versionLine(row.modelData)
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        implicitWidth: badgeText.implicitWidth + 20
                        implicitHeight: 26
                        radius: 8
                        color: Qt.rgba(page.badgeColor(row.modelData.compatibility).r,
                                        page.badgeColor(row.modelData.compatibility).g,
                                        page.badgeColor(row.modelData.compatibility).b,
                                        0.12)
                        border.color: Qt.rgba(page.badgeColor(row.modelData.compatibility).r,
                                              page.badgeColor(row.modelData.compatibility).g,
                                              page.badgeColor(row.modelData.compatibility).b,
                                              0.35)
                        border.width: 1

                        Text {
                            id: badgeText
                            anchors.centerIn: parent
                            text: row.modelData.compatibilityLabel
                            color: page.badgeColor(row.modelData.compatibility)
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }

                    Rectangle {
                        implicitWidth: 74
                        implicitHeight: 28
                        radius: 8
                        color: removeMouse.containsMouse ? Theme.surfaceHover : "transparent"
                        border.color: Theme.border
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: "Remove"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }

                        MouseArea {
                            id: removeMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Library.removeGame(row.modelData.packageId)
                        }
                    }
                }
            }
        }

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Library.available && Library.games.length === 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignCenter
                spacing: 10

                Text {
                    text: "Your library is empty"
                    color: Theme.textPrimary
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                    Layout.alignment: Qt.AlignHCenter
                }

                Text {
                    text: "Add APK inspects the file and records what it found: package id,\nversion, native ABI and the application label. It does not install it."
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                    horizontalAlignment: Text.AlignHCenter
                    Layout.alignment: Qt.AlignHCenter
                }

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: 280
                    implicitHeight: 34
                    radius: 9
                    color: Theme.accentSoft
                    border.color: Qt.rgba(0.49, 0.36, 1.0, 0.4)
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "Installation needs the guest transport (Milestone 1)"
                        color: Theme.accent
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }
                }
            }
        }

        Card {
            Layout.fillWidth: true

            Text {
                text: "A package in the library is not a compatibility claim."
                color: Theme.warning
                font.pixelSize: 13
                font.weight: Font.DemiBold
                font.family: Theme.fontFamily
            }

            Text {
                text: "Every record starts as Unverified. VelDroid only shows Tested, Partially tested or Incompatible after a run on listed hardware, and no entry here means the game is installed or playable."
                color: Theme.textSecondary
                font.pixelSize: 12
                font.family: Theme.fontFamily
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Text {
                text: "Records: " + Library.libraryPath
                color: Theme.textMuted
                font.pixelSize: 10
                font.family: Theme.fontFamily
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }
        }
    }
}
