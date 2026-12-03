import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: 18

        ColumnLayout {
            spacing: 4
            Layout.fillWidth: true

            Text {
                text: "Home"
                color: Theme.textPrimary
                font.pixelSize: 26
                font.weight: Font.DemiBold
                font.family: Theme.fontFamily
            }

            Text {
                text: "Android gaming, configured around your PC."
                color: Theme.textSecondary
                font.pixelSize: 13
                font.family: Theme.fontFamily
            }
        }

        Card {
            Layout.fillWidth: true

            RowLayout {
                Layout.fillWidth: true
                spacing: 18

                Rectangle {
                    Layout.preferredWidth: 56
                    Layout.preferredHeight: 56
                    radius: 14
                    color: Theme.accentSoft
                    border.color: Qt.rgba(0.49, 0.36, 1.0, 0.4)
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "V"
                        color: Theme.accent
                        font.pixelSize: 26
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3

                    Text {
                        text: "Default instance"
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        font.family: Theme.fontFamily
                    }

                    Text {
                        text: "Not created yet. The Android image and QEMU launch path arrive with Milestone 1."
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                Rectangle {
                    implicitWidth: 96
                    implicitHeight: 34
                    radius: 9
                    color: "transparent"
                    border.color: Theme.border
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "Not booted"
                        color: Theme.textMuted
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            StatTile {
                Layout.fillWidth: true
                title: "Recommended profile"
                value: App.recommendation.preset
                hint: App.recommendation.vcpus + " vCPU · " + App.recommendation.ramMb + " MB RAM"
                valueColor: Theme.accent
            }

            StatTile {
                Layout.fillWidth: true
                title: "CPU"
                value: App.hardware.logicalCores > 0
                       ? App.hardware.physicalCores + "C / " + App.hardware.logicalCores + "T"
                       : "Unknown"
                hint: App.hardware.cpu.length > 0 ? App.hardware.cpu : "Probe not available"
            }

            StatTile {
                Layout.fillWidth: true
                title: "Memory"
                value: App.hardware.ram
                hint: "Available: " + App.hardware.ramAvailable
            }

            StatTile {
                Layout.fillWidth: true
                title: "Virtualization"
                value: App.hardware.whpx ? "WHPX ready" : "Unavailable"
                hint: App.hardware.whpx ? "Hardware CPU acceleration" : "Software fallback only"
                valueColor: App.hardware.whpx ? Theme.success : Theme.warning
            }
        }

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Text {
                text: "Recent games"
                color: Theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
                font.family: Theme.fontFamily
            }

            Item {
                Layout.fillHeight: true
                Layout.fillWidth: true
                implicitHeight: 120

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 6

                    Text {
                        text: "No games yet"
                        color: Theme.textSecondary
                        font.pixelSize: 14
                        font.family: Theme.fontFamily
                        horizontalAlignment: Text.AlignHCenter
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text {
                        text: "APK installation is implemented in Milestone 2/5."
                        color: Theme.textMuted
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
            }
        }
    }
}
