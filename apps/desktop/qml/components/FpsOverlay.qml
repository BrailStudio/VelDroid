import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Small bottom-right overlay, in the same place BlueStacks puts its frame-rate
// counter. It never shows a number that was not measured by the frame bridge.
Rectangle {
    id: overlay

    property bool measured: false
    property real fps: 0
    readonly property string label: measured ? "FPS " + Math.round(fps) : "FPS --"

    implicitWidth: 78
    implicitHeight: 28
    radius: 8
    color: Qt.rgba(0.02, 0.03, 0.06, 0.72)
    border.width: 1
    border.color: measured ? Qt.rgba(0.2, 0.83, 0.6, 0.55)
                           : Qt.rgba(1.0, 1.0, 1.0, 0.14)
    z: 100

    RowLayout {
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: 6
            implicitHeight: 6
            radius: 3
            color: overlay.measured ? Theme.success : Theme.textMuted
        }

        Text {
            Layout.alignment: Qt.AlignVCenter
            text: overlay.label
            color: overlay.measured ? Theme.textPrimary : Theme.textMuted
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.family: Theme.fontFamily
        }
    }

    HoverHandler {
        id: hover
    }

    ToolTip.visible: hover.hovered
    ToolTip.text: overlay.measured
                  ? "Measured presented frames over the last second"
                  : "Not measured: the graphics bridge has not reported a frame yet"
}
