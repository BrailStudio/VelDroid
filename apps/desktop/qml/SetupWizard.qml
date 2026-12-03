import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root

    title: "Set up VelDroid"
    modal: true
    width: 660
    height: 560
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    closePolicy: Popup.CloseOnEscape

    property int step: 0
    property var stepTitles: ["Welcome", "Compatibility", "Performance", "Storage", "Ready"]

    function reset() {
        step = 0
        open()
    }

    contentItem: ColumnLayout {
        spacing: 16

        RowLayout {
            spacing: 8

            Repeater {
                model: root.stepTitles.length

                delegate: Rectangle {
                    required property int index

                    width: index === root.step ? 26 : 8
                    height: 8
                    radius: 4
                    color: index === root.step ? Theme.accent : Theme.border
                }
            }

            Item { Layout.fillWidth: true }

            Text {
                text: "Step " + (root.step + 1) + " of " + root.stepTitles.length
                color: Theme.textMuted
                font.pixelSize: 11
                font.family: Theme.fontFamily
            }
        }

        Text {
            text: root.stepTitles[root.step]
            color: Theme.textPrimary
            font.pixelSize: 22
            font.weight: Font.DemiBold
            font.family: Theme.fontFamily
        }

        StackLayout {
            currentIndex: root.step
            Layout.fillWidth: true
            Layout.fillHeight: true

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 12

                    Text {
                        text: "VelDroid runs Android inside a managed virtual device, tuned around the PC it is installed on."
                        color: Theme.textSecondary
                        font.pixelSize: 13
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "This build is a pre-alpha scaffold: the desktop shell and core logic exist, the Android guest does not boot yet. The wizard persists nothing."
                        color: Theme.warning
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 10

                    Text {
                        text: App.hardwareSummary
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Theme.border
                    }

                    Text {
                        text: App.hardware.whpxDetail
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "VelDroid never disables Hyper-V, VBS, Credential Guard or Memory Integrity to make the emulator work."
                        color: Theme.textMuted
                        font.pixelSize: 11
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    Text {
                        text: "Recommended starting profile: " + App.recommendation.preset
                        color: Theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        font.family: Theme.fontFamily
                    }

                    Text {
                        text: App.recommendation.vcpus + " virtual CPUs  ·  "
                              + App.recommendation.ramMb + " MB RAM  ·  "
                              + App.recommendation.resolution + "  ·  "
                              + App.recommendation.fps + " FPS target"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Repeater {
                        model: App.recommendation.rationale

                        delegate: Text {
                            required property string modelData

                            text: "•  " + modelData
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    Text {
                        text: "Free disk space: " + App.hardware.freeDisk
                        color: Theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        font.family: Theme.fontFamily
                    }

                    Text {
                        text: "Instances will live under %LOCALAPPDATA%\\VelDroid by default, with the Android image and virtual disks separate from the application binaries. A location picker is Milestone 2."
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 10

                    Text {
                        text: "The scaffold is ready."
                        color: Theme.success
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        font.family: Theme.fontFamily
                    }

                    Text {
                        text: "Next engineering step: boot an AOSP-derived x86_64 image through QEMU with WHPX, measure the actual renderer and record frame pacing before claiming any game support."
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Item { Layout.fillHeight: true }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Layout.topMargin: 4

            Item { Layout.fillWidth: true }

            Button {
                text: "Back"
                enabled: root.step > 0
                onClicked: root.step -= 1
            }

            Button {
                text: root.step === root.stepTitles.length - 1 ? "Finish" : "Continue"
                onClicked: {
                    if (root.step === root.stepTitles.length - 1) {
                        root.close()
                    } else {
                        root.step += 1
                    }
                }
            }
        }
    }
}
