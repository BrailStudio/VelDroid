import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    function vcpuOptions() {
        var out = [];
        for (var i = 1; i <= Math.max(1, Instance.vcpuLimit); ++i)
            out.push(i.toString());
        return out;
    }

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
                        enabled: Instance.writable
                        model: page.vcpuOptions()
                        currentIndex: Math.max(0, model.indexOf(Instance.vcpus.toString()))
                        onActivated: Instance.vcpus = parseInt(currentText, 10)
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
                        enabled: Instance.writable
                        from: 512
                        to: Math.max(2048, Instance.ramLimitMb)
                        stepSize: 512
                        value: Instance.ramMb
                        onMoved: Instance.ramMb = Math.round(value)
                    }

                    Text {
                        Layout.preferredWidth: 64
                        text: Instance.ramMb + " MB"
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
                        enabled: Instance.writable
                        model: ["30", "60", "90", "120", "144"]
                        currentIndex: Math.max(0, model.indexOf(Instance.fpsTarget.toString()))
                        onActivated: Instance.fpsTarget = parseInt(currentText, 10)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.border
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "Profile"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                    }

                    Text {
                        text: Instance.presetLabel
                        color: Instance.preset === "custom" ? Theme.warning : Theme.accent
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }
                }

                Repeater {
                    model: Instance.warnings

                    delegate: Text {
                        required property string modelData

                        Layout.fillWidth: true
                        text: "•  " + modelData
                        color: Theme.warning
                        font.pixelSize: 11
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            Layout.fillWidth: true
                            text: Instance.status
                            color: Instance.writable ? Theme.textSecondary : Theme.danger
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            text: Instance.dirty ? "Unsaved changes" : "No unsaved changes"
                            color: Instance.dirty ? Theme.warning : Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }

                    Rectangle {
                        implicitWidth: 118
                        implicitHeight: 32
                        radius: 8
                        opacity: Instance.writable ? 1.0 : 0.5
                        color: recommendMouse.containsMouse ? Theme.surfaceHover : Theme.surfaceAlt
                        border.color: Theme.border
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: "Recommended"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }

                        MouseArea {
                            id: recommendMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Instance.writable ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (Instance.writable)
                                    Instance.applyRecommendation();
                            }
                        }
                    }

                    Rectangle {
                        implicitWidth: 78
                        implicitHeight: 32
                        radius: 8
                        opacity: Instance.writable && Instance.dirty ? 1.0 : 0.5
                        color: saveMouse.containsMouse && Instance.dirty ? Theme.accentSoft : Theme.surfaceAlt
                        border.color: Instance.writable && Instance.dirty
                                      ? Qt.rgba(0.49, 0.36, 1.0, 0.5)
                                      : Theme.border
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: "Save"
                            color: Instance.writable && Instance.dirty ? Theme.textPrimary : Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }

                        MouseArea {
                            id: saveMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Instance.writable && Instance.dirty
                                         ? Qt.PointingHandCursor
                                         : Qt.ArrowCursor
                            onClicked: {
                                if (Instance.writable && Instance.dirty)
                                    Instance.save();
                            }
                        }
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
                        enabled: Instance.writable
                        checked: Instance.audioEnabled
                        onToggled: Instance.audioEnabled = checked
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
                    text: "The instance configuration is written atomically to " + Instance.configPath
                          + ". Support bundles and log export arrive with Milestone 5."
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
