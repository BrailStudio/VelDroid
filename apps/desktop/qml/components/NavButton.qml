import QtQuick

Rectangle {
    id: root

    property string label: ""
    property string glyph: ""
    property bool active: false
    signal clicked()

    implicitHeight: 44
    radius: 12
    color: root.active ? Theme.accentSoft : (hover.hovered ? Theme.surfaceAlt : "transparent")
    border.width: 1
    border.color: root.active ? Qt.rgba(0.49, 0.36, 1.0, 0.55) : "transparent"

    Row {
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.leftMargin: 14
        spacing: 12

        Text {
            width: 18
            text: root.glyph
            color: root.active ? Theme.accent : Theme.textMuted
            font.pixelSize: 14
            font.family: Theme.fontFamily
            horizontalAlignment: Text.AlignHCenter
        }

        Text {
            text: root.label
            color: root.active ? Theme.textPrimary : Theme.textSecondary
            font.pixelSize: 14
            font.family: Theme.fontFamily
            font.weight: root.active ? Font.DemiBold : Font.Normal
        }
    }

    HoverHandler {
        id: hover
    }

    TapHandler {
        onTapped: root.clicked()
    }
}
