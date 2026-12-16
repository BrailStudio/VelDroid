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
                        Layout.fillWidth: true
                        text: Instance.writable
                              ? Instance.vcpus + " vCPUs · " + Instance.ramMb + " MB RAM · "
                                + Instance.fpsTarget + " FPS target · " + Instance.presetLabel
                                + (Instance.dirty ? " · unsaved changes" : "")
                              : Instance.status
                        color: Instance.writable ? Theme.textSecondary : Theme.danger
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        Layout.fillWidth: true
                        text: Instance.loadState === "new"
                              ? "Configuration only; saving creates " + Instance.configPath
                                + ". Booting needs the QEMU build and a guest image (Milestone 1)."
                              : "Configuration only. Booting needs the QEMU build and a guest image (Milestone 1)."
                        color: Theme.textMuted
                        font.pixelSize: 11
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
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

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: "Library"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                    Layout.fillWidth: true
                }

                Text {
                    text: Library.games.length === 1
                          ? "1 record"
                          : Library.games.length + " records"
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontFamily
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 6

                Repeater {
                    model: Library.games.slice(0, 4)

                    delegate: RowLayout {
                        id: recentRow

                        required property var modelData

                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            text: recentRow.modelData.name.length > 0
                                  ? recentRow.modelData.name
                                  : recentRow.modelData.packageId
                            color: Theme.textPrimary
                            font.pixelSize: 12
                            font.family: Theme.fontFamily
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        Text {
                            text: recentRow.modelData.compatibilityLabel
                            color: recentRow.modelData.compatibility === "tested"
                                   ? Theme.success
                                   : (recentRow.modelData.compatibility === "incompatible"
                                      ? Theme.danger
                                      : Theme.warning)
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: Library.games.length === 0
                    text: Library.available
                          ? "No games yet. Add an APK in My Games; only its metadata is recorded."
                          : "The game library could not be opened: " + Library.unavailableReason
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                }

                Item {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                }

                Text {
                    Layout.fillWidth: true
                    text: "Nothing is installed or booted here yet. Compatibility stays Unverified until a test on listed hardware says otherwise."
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
