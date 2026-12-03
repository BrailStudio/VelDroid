import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    property int ramMb: App.recommendation.ramMb
    property int vcpus: App.recommendation.vcpus
    property int fpsTarget: 60
    property bool audioEnabled: true

    ScrollView {
        anchors.fill: parent
        clip: true

        ColumnLayout {
            width: page.width - Theme.pageMargin * 2
            x: Theme.pageMargin
            y: Theme.pageMargin
            spacing: 16

            ColumnLayout {
                spacing: 4
                Layout.fillWidth: true

                Text {
                    text: "Settings"
                    color: Theme.textPrimary
                    font.pixelSize: 26
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                Text {
                    text: "Every advanced setting must explain itself and have a safe default."
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                }
            }

            Card {
                Layout.fillWidth: true

                Text {
                    text: "Performance"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                RowLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: "Virtual CPUs"
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontFamily
                        }

                        Text {
                            text: "Leave at least one logical processor for Windows."
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }

                    ComboBox {
                        Layout.preferredWidth: 140
                        model: ["2", "4", "6", "8"]
                        currentIndex: Math.max(0, model.indexOf(page.vcpus.toString()))
                        onActivated: page.vcpus = parseInt(currentText, 10)
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: "Guest RAM (MB)"
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontFamily
                        }

                        Text {
                            text: "VelDroid caps this at half of installed memory."
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }

                    Slider {
                        Layout.preferredWidth: 220
                        from: 1024
                        to: Math.max(2048, Math.min(8192, App.recommendation.ramMb * 2))
                        stepSize: 512
                        value: page.ramMb
                        onMoved: page.ramMb = Math.round(value)
                    }

                    Text {
                        Layout.preferredWidth: 64
                        text: page.ramMb + " MB"
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "FPS target"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                    }

                    ComboBox {
                        Layout.preferredWidth: 140
                        model: ["30", "60", "90", "120", "144"]
                        currentIndex: Math.max(0, model.indexOf(page.fpsTarget.toString()))
                        onActivated: page.fpsTarget = parseInt(currentText, 10)
                    }
                }
            }

            Card {
                Layout.fillWidth: true

                Text {
                    text: "Graphics"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                RowLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: "Renderer"
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontFamily
                        }

                        Text {
                            text: "Only the software rasterizer is available until a bridge passes validation."
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                            wrapMode: Text.WordWrap
                        }
                    }

                    Rectangle {
                        implicitWidth: 210
                        implicitHeight: 32
                        radius: 8
                        color: Theme.surfaceAlt
                        border.color: Theme.border
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: App.rendererLabel
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "CPU acceleration"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                    }

                    Text {
                        text: App.accelerationLabel
                        color: App.hardware.whpx ? Theme.success : Theme.warning
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }
                }
            }

            Card {
                Layout.fillWidth: true

                Text {
                    text: "Audio and integration"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "Android audio output"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                    }

                    Switch {
                        checked: page.audioEnabled
                        onToggled: page.audioEnabled = checked
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "Shared folders"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "None authorised"
                        color: Theme.textMuted
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "Clipboard synchronization"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "Requires explicit permission"
                        color: Theme.textMuted
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }
                }
            }

            Card {
                Layout.fillWidth: true

                Text {
                    text: "Diagnostics"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                Text {
                    text: App.hardwareSummary
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Text {
                    text: App.hardware.whpxDetail
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Text {
                    text: "Settings persistence, support bundles and log export arrive with Milestone 2 and 5."
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            Item {
                Layout.fillHeight: true
                implicitHeight: 8
            }
        }
    }
}
