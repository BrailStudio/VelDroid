import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property string title: ""
    property string value: ""
    property string hint: ""
    property color valueColor: Theme.textPrimary

    color: Theme.surface
    radius: Theme.radius
    border.color: Theme.border
    border.width: 1
    implicitHeight: 96

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 6

        Text {
            text: root.title.toUpperCase()
            color: Theme.textMuted
            font.pixelSize: 10
            font.letterSpacing: 1.1
            font.family: Theme.fontFamily
        }

        Text {
            text: root.value
            color: root.valueColor
            font.pixelSize: 18
            font.weight: Font.DemiBold
            font.family: Theme.fontFamily
            Layout.fillWidth: true
            elide: Text.ElideRight
        }

        Text {
            text: root.hint
            color: Theme.textMuted
            font.pixelSize: 11
            font.family: Theme.fontFamily
            visible: root.hint.length > 0
            Layout.fillWidth: true
            elide: Text.ElideRight
        }

        Item { Layout.fillHeight: true }
    }
}
