import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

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
                    text: "My Games"
                    color: Theme.textPrimary
                    font.pixelSize: 26
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                Text {
                    text: "Installed Android apps and games, with honest compatibility status."
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                }
            }

            Rectangle {
                implicitWidth: 130
                implicitHeight: 38
                radius: 10
                color: Theme.surfaceAlt
                border.color: Theme.border
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: "Install APK"
                    color: Theme.textMuted
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                }
            }
        }

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true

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
                    text: "Once an instance can boot, APKs installed here will appear with a\ncompatibility badge: Tested, Partially tested, Unverified or Incompatible."
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                    horizontalAlignment: Text.AlignHCenter
                    Layout.alignment: Qt.AlignHCenter
                }

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: 260
                    implicitHeight: 34
                    radius: 9
                    color: Theme.accentSoft
                    border.color: Qt.rgba(0.49, 0.36, 1.0, 0.4)
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "Waiting for Milestone 1: Android boot"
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
                text: "A package installing is not a compatibility claim."
                color: Theme.warning
                font.pixelSize: 13
                font.weight: Font.DemiBold
                font.family: Theme.fontFamily
            }

            Text {
                text: "VelDroid must not imply that a game is supported merely because its APK installs. Test results and known issues are recorded per title."
                color: Theme.textSecondary
                font.pixelSize: 12
                font.family: Theme.fontFamily
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }
}
