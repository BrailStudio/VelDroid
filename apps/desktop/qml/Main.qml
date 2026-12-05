import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window

    width: 1280
    height: 820
    minimumWidth: 1024
    minimumHeight: 680
    visible: true
    title: "VelDroid"
    color: Theme.background

    property int currentPage: 0
    property var pageTitles: ["Home", "My Games", "Keymapping", "Performance", "Settings"]
    property var pageSubtitles: [
        "Instance status and host overview",
        "Installed Android applications",
        "Visual keyboard and mouse editor",
        "Measured metrics and profile selection",
        "Emulator configuration"
    ]

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.preferredWidth: 246
            Layout.fillHeight: true
            color: Theme.surface

            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: Theme.border
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 6

                RowLayout {
                    spacing: 10

                    Rectangle {
                        implicitWidth: 36
                        implicitHeight: 36
                        radius: 10
                        color: Theme.accentSoft
                        border.color: Qt.rgba(0.49, 0.36, 1.0, 0.5)
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: "V"
                            color: Theme.accent
                            font.pixelSize: 18
                            font.weight: Font.Bold
                            font.family: Theme.fontFamily
                        }
                    }

                    ColumnLayout {
                        spacing: 0

                        Text {
                            text: "VelDroid"
                            color: Theme.textPrimary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            font.family: Theme.fontFamily
                        }

                        Text {
                            text: "pre-alpha " + App.version
                            color: Theme.textMuted
                            font.pixelSize: 10
                            font.family: Theme.fontFamily
                        }
                    }
                }

                Item { implicitHeight: 10 }

                NavButton {
                    Layout.fillWidth: true
                    label: "Home"
                    glyph: "H"
                    active: window.currentPage === 0
                    onClicked: window.currentPage = 0
                }

                NavButton {
                    Layout.fillWidth: true
                    label: "My Games"
                    glyph: "G"
                    active: window.currentPage === 1
                    onClicked: window.currentPage = 1
                }

                NavButton {
                    Layout.fillWidth: true
                    label: "Keymapping"
                    glyph: "K"
                    active: window.currentPage === 2
                    onClicked: window.currentPage = 2
                }

                NavButton {
                    Layout.fillWidth: true
                    label: "Performance"
                    glyph: "P"
                    active: window.currentPage === 3
                    onClicked: window.currentPage = 3
                }

                NavButton {
                    Layout.fillWidth: true
                    label: "Settings"
                    glyph: "S"
                    active: window.currentPage === 4
                    onClicked: window.currentPage = 4
                }

                Item { Layout.fillHeight: true }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 58
                    radius: 12
                    color: Theme.surfaceAlt
                    border.color: Theme.border
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 2

                        Text {
                            text: "Milestone 0"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            font.family: Theme.fontFamily
                        }

                        Text {
                            text: "Scaffold, core logic, CI. Android boot is next."
                            color: Theme.textMuted
                            font.pixelSize: 10
                            font.family: Theme.fontFamily
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 70
                color: Theme.background

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Theme.border
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.pageMargin
                    anchors.rightMargin: Theme.pageMargin
                    spacing: 12

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        Text {
                            text: window.pageTitles[window.currentPage]
                            color: Theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            font.family: Theme.fontFamily
                        }

                        Text {
                            text: window.pageSubtitles[window.currentPage]
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }

                    Rectangle {
                        implicitWidth: 176
                        implicitHeight: 32
                        radius: 8
                        color: App.hardware.whpx ? Qt.rgba(0.2, 0.83, 0.6, 0.12)
                                                 : Qt.rgba(0.98, 0.75, 0.14, 0.10)
                        border.color: App.hardware.whpx ? Qt.rgba(0.2, 0.83, 0.6, 0.35)
                                                        : Qt.rgba(0.98, 0.75, 0.14, 0.35)
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: App.hardware.whpx ? "WHPX available" : "WHPX unavailable"
                            color: App.hardware.whpx ? Theme.success : Theme.warning
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }

                    Rectangle {
                        implicitWidth: 116
                        implicitHeight: 32
                        radius: 8
                        color: Theme.surfaceAlt
                        border.color: Theme.border
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: "Setup wizard"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: wizard.open()
                        }
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: window.currentPage

                HomePage {}
                MyGamesPage {}
                KeymappingPage {}
                PerformancePage {}
                SettingsPage {}
            }
        }
    }

    SetupWizard {
        id: wizard
    }

    FpsOverlay {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 20
        anchors.bottomMargin: 20
        measured: App.fpsMeasured
        fps: App.fps
    }
}
