import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    property int selectedPreset: 1

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: 18

        ColumnLayout {
            spacing: 4
            Layout.fillWidth: true

            Text {
                text: "Performance"
                color: Theme.textPrimary
                font.pixelSize: 26
                font.weight: Font.DemiBold
                font.family: Theme.fontFamily
            }

            Text {
                text: "Measured values only. Anything that is not measured is labelled as unavailable."
                color: Theme.textSecondary
                font.pixelSize: 13
                font.family: Theme.fontFamily
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            Repeater {
                model: [
                    { name: "Low", blurb: "Stability first, lower resolution, 30 FPS cap." },
                    { name: "Medium", blurb: "Balanced image quality, 60 FPS where supported." },
                    { name: "High", blurb: "Higher DPI and frame targets within safe host limits." }
                ]

                delegate: Rectangle {
                    id: presetCard

                    required property int index
                    required property var modelData

                    Layout.fillWidth: true
                    implicitHeight: 132
                    radius: Theme.radius
                    color: page.selectedPreset === presetCard.index ? Theme.accentSoft : Theme.surface
                    border.width: 1
                    border.color: page.selectedPreset === presetCard.index
                                  ? Qt.rgba(0.49, 0.36, 1.0, 0.6)
                                  : Theme.border

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: presetCard.modelData.name
                                color: Theme.textPrimary
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                                Layout.fillWidth: true
                            }

                            Text {
                                visible: presetCard.modelData.name === App.recommendation.preset
                                text: "RECOMMENDED"
                                color: Theme.cyan
                                font.pixelSize: 9
                                font.letterSpacing: 0.8
                                font.family: Theme.fontFamily
                            }
                        }

                        Text {
                            text: presetCard.modelData.blurb
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontFamily
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Item { Layout.fillHeight: true }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.selectedPreset = presetCard.index
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            StatTile {
                Layout.fillWidth: true
                title: "Renderer"
                value: "Software rasterizer"
                hint: "No graphics bridge is validated yet"
                valueColor: Theme.textPrimary
            }

            StatTile {
                Layout.fillWidth: true
                title: "CPU acceleration"
                value: App.hardware.whpx ? "WHPX" : "TCG only"
                hint: App.hardware.whpx ? "Hardware-assisted CPU" : "Software emulation"
                valueColor: App.hardware.whpx ? Theme.success : Theme.warning
            }

            StatTile {
                Layout.fillWidth: true
                title: "Guest FPS"
                value: App.fpsMeasured ? Math.round(App.fps) + " FPS" : "Not measured"
                hint: App.fpsMeasured ? "Presented frames over the last second"
                                      : "Requires a running instance"
            }

            StatTile {
                Layout.fillWidth: true
                title: "Frame time"
                value: "Not measured"
                hint: "1% low shown when reliable"
            }
        }

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Text {
                text: "Why this recommendation"
                color: Theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
                font.family: Theme.fontFamily
            }

            Repeater {
                model: App.recommendation.rationale

                Text {
                    required property string modelData
                    text: "•  " + modelData
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            Item { Layout.fillHeight: true }
        }
    }
}
