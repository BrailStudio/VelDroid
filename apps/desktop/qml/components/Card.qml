import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property int padding: 18
    default property alias content: contentColumn.data

    color: Theme.surface
    radius: Theme.radius
    border.color: Theme.border
    border.width: 1
    implicitHeight: contentColumn.implicitHeight + padding * 2
    implicitWidth: 240

    ColumnLayout {
        id: contentColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.padding
        spacing: 12
    }
}
