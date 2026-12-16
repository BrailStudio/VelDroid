import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    /// Role whose binding is waiting for a key press.
    property string captureRole: ""

    function roles() {
        if (Keymap.selectedControl.type === "dpad")
            return ["up", "down", "left", "right"];
        return ["primary", "secondary"];
    }

    function bindingFor(role) {
        return Keymap.selectedControl[role] || "";
    }

    /// Maps a Qt key event to the canonical name used by the profile format
    /// (`docs/keymapping-format.md`). Empty when the key has no name.
    function keyName(event) {
        switch (event.key) {
        case Qt.Key_Space: return "SPACE";
        case Qt.Key_Shift: return "SHIFT";
        case Qt.Key_Control: return "CTRL";
        case Qt.Key_Alt: return "ALT";
        case Qt.Key_Meta: return "WIN";
        case Qt.Key_Tab: return "TAB";
        case Qt.Key_Return:
        case Qt.Key_Enter: return "ENTER";
        case Qt.Key_Escape: return "ESC";
        case Qt.Key_Backspace: return "BACKSPACE";
        case Qt.Key_CapsLock: return "CAPSLOCK";
        case Qt.Key_Insert: return "INSERT";
        case Qt.Key_Delete: return "DELETE";
        case Qt.Key_Home: return "HOME";
        case Qt.Key_End: return "END";
        case Qt.Key_PageUp: return "PAGEUP";
        case Qt.Key_PageDown: return "PAGEDOWN";
        case Qt.Key_Up: return "UP";
        case Qt.Key_Down: return "DOWN";
        case Qt.Key_Left: return "LEFT";
        case Qt.Key_Right: return "RIGHT";
        case Qt.Key_NumLock: return "NUMLOCK";
        case Qt.Key_ScrollLock: return "SCROLLLOCK";
        }
        if (event.key >= Qt.Key_F1 && event.key <= Qt.Key_F24)
            return "F" + (event.key - Qt.Key_F1 + 1);

        var text = (event.text || "").toUpperCase();
        if (text.length === 1 && text.charCodeAt(0) > 32 && text.charCodeAt(0) < 127)
            return text;
        return "";
    }

    function beginCapture(role) {
        if (!Keymap.available)
            return;
        captureRole = role;
        keySink.forceActiveFocus();
    }

    function endCapture() {
        captureRole = "";
        keySink.focus = false;
    }

    // Takes key presses while a binding is being edited. Invisible and only
    // focused for the duration of the capture.
    Item {
        id: keySink

        anchors.fill: parent
        z: -1

        Keys.onPressed: function(event) {
            if (page.captureRole === "")
                return;

            var name = page.keyName(event);
            event.accepted = true;

            var role = page.captureRole;
            page.endCapture();

            if (name === "") {
                Keymap.assignKey(role, "");
                return;
            }
            Keymap.assignKey(role, name);
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: 16

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                spacing: 4
                Layout.fillWidth: true

                Text {
                    text: "Keymapping"
                    color: Theme.textPrimary
                    font.pixelSize: 26
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }

                Text {
                    Layout.fillWidth: true
                    text: "Drag controls onto the screen. Coordinates are stored normalized, so profiles survive resolution changes."
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontFamily
                    wrapMode: Text.WordWrap
                }
            }

            Repeater {
                model: [
                    { action: "undo", label: "Undo", enabled: Keymap.canUndo },
                    { action: "redo", label: "Redo", enabled: Keymap.canRedo },
                    { action: "reset", label: "Reset", enabled: Keymap.available },
                    { action: "save", label: "Save profile",
                      enabled: Keymap.available && !Keymap.hasErrors
                               && (Keymap.dirty || !Keymap.storedProfileExists) }
                ]

                delegate: Rectangle {
                    id: actionButton

                    required property int index
                    required property var modelData

                    implicitWidth: actionButton.modelData.action === "save" ? 118 : 74
                    implicitHeight: 34
                    radius: 9
                    opacity: actionButton.modelData.enabled ? 1.0 : 0.45
                    color: actionButton.modelData.action === "save"
                           ? Theme.accentSoft
                           : (actionMouse.containsMouse && actionButton.modelData.enabled
                              ? Theme.surfaceHover
                              : Theme.surfaceAlt)
                    border.width: 1
                    border.color: actionButton.modelData.action === "save"
                                  ? Qt.rgba(0.49, 0.36, 1.0, 0.5)
                                  : Theme.border

                    Text {
                        anchors.centerIn: parent
                        text: actionButton.modelData.label
                        color: actionButton.modelData.action === "save"
                               ? Theme.accent
                               : Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontFamily
                    }

                    MouseArea {
                        id: actionMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: actionButton.modelData.enabled
                                     ? Qt.PointingHandCursor
                                     : Qt.ArrowCursor
                        onClicked: {
                            if (!actionButton.modelData.enabled)
                                return;
                            switch (actionButton.modelData.action) {
                            case "undo": Keymap.undo(); break;
                            case "redo": Keymap.redo(); break;
                            case "reset": Keymap.resetToDefault(); break;
                            case "save": Keymap.save(); break;
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 14

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Theme.radius
                color: Theme.surface
                border.color: Theme.border
                border.width: 1

                Rectangle {
                    id: screenArea
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 36, (parent.height - 36) * 16 / 9)
                    height: width * 9 / 16
                    radius: 10
                    clip: true

                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#16324A" }
                        GradientStop { position: 1.0; color: "#0A1622" }
                    }

                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 40
                        horizontalAlignment: Text.AlignHCenter
                        text: "Keymap preview. The live game screen appears in Milestone 4."
                        color: Qt.rgba(1, 1, 1, 0.24)
                        font.pixelSize: 13
                        font.family: Theme.fontFamily
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: Keymap.controls

                        delegate: Rectangle {
                            id: node

                            required property var modelData

                            /// Live drag offset in pixels; the profile is only
                            /// updated on release, so the model never changes
                            /// underneath the pointer.
                            property real dragX: 0
                            property real dragY: 0

                            width: Math.max(44, screenArea.width * node.modelData.w)
                            height: Math.max(44, screenArea.height * node.modelData.h)
                            radius: Math.min(12, Math.min(width, height) / 2)
                            x: screenArea.width * node.modelData.x - width / 2 + node.dragX
                            y: screenArea.height * node.modelData.y - height / 2 + node.dragY
                            color: node.modelData.selected
                                   ? Qt.rgba(0.49, 0.36, 1.0, 0.82)
                                   : Qt.rgba(0.09, 0.12, 0.18, 0.78)
                            border.width: 1.5
                            border.color: node.modelData.selected
                                          ? "#B8A6FF"
                                          : Qt.rgba(0.49, 0.36, 1.0, 0.45)

                            Text {
                                anchors.centerIn: parent
                                width: parent.width - 8
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: node.modelData.typeLabel
                                color: "#F2F4FA"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                            }

                            MouseArea {
                                id: dragArea

                                anchors.fill: parent
                                enabled: Keymap.available
                                cursorShape: dragArea.pressed
                                             ? Qt.ClosedHandCursor
                                             : Qt.OpenHandCursor

                                property real pressX: 0
                                property real pressY: 0
                                property real originX: 0
                                property real originY: 0

                                onPressed: function(mouse) {
                                    dragArea.pressX = mouse.x
                                    dragArea.pressY = mouse.y
                                    dragArea.originX = node.x
                                    dragArea.originY = node.y
                                }

                                onPositionChanged: function(mouse) {
                                    if (!dragArea.pressed)
                                        return;

                                    var baseX = screenArea.width * node.modelData.x - node.width / 2
                                    var baseY = screenArea.height * node.modelData.y - node.height / 2
                                    var targetX = Math.max(0, Math.min(screenArea.width - node.width,
                                                                       dragArea.originX + (mouse.x - dragArea.pressX)))
                                    var targetY = Math.max(0, Math.min(screenArea.height - node.height,
                                                                       dragArea.originY + (mouse.y - dragArea.pressY)))
                                    node.dragX = targetX - baseX
                                    node.dragY = targetY - baseY
                                }

                                // Selection and the move are applied only on release.
                                // Both rebuild this delegate, which would cancel an
                                // in-flight drag.
                                onReleased: {
                                    var moved = Math.abs(node.dragX) > 0.5
                                                || Math.abs(node.dragY) > 0.5;
                                    var nx = node.modelData.x + node.dragX / screenArea.width
                                    var ny = node.modelData.y + node.dragY / screenArea.height
                                    node.dragX = 0
                                    node.dragY = 0

                                    if (moved)
                                        Keymap.moveControl(node.modelData.id, nx, ny);
                                    Keymap.selectControl(node.modelData.id);
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 320
                Layout.fillHeight: true
                radius: Theme.radius
                color: Theme.surface
                border.color: Theme.border
                border.width: 1

                ScrollView {
                    id: panelScroll

                    anchors.fill: parent
                    anchors.margins: 16
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: panelScroll.availableWidth
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: "Controls"
                                color: Theme.textPrimary
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                                Layout.fillWidth: true
                            }

                            Text {
                                text: Keymap.controls.length + " · " + Keymap.profileName
                                color: Theme.textMuted
                                font.pixelSize: 11
                                font.family: Theme.fontFamily
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Repeater {
                                model: Keymap.controls

                                delegate: Rectangle {
                                    id: controlRow

                                    required property var modelData

                                    Layout.fillWidth: true
                                    implicitHeight: 42
                                    radius: Theme.radiusSmall
                                    color: controlRow.modelData.selected
                                           ? Theme.accentSoft
                                           : "transparent"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            text: controlRow.modelData.id
                                            color: Theme.textPrimary
                                            font.pixelSize: 12
                                            font.family: Theme.fontFamily
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            text: controlRow.modelData.typeLabel
                                            color: Theme.textMuted
                                            font.pixelSize: 11
                                            font.family: Theme.fontFamily
                                        }

                                        Text {
                                            text: controlRow.modelData.keySummary === ""
                                                  ? "—"
                                                  : controlRow.modelData.keySummary
                                            color: Theme.cyan
                                            font.pixelSize: 11
                                            font.family: Theme.fontFamily
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: Keymap.selectControl(controlRow.modelData.id)
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 1
                            color: Theme.border
                        }

                        Text {
                            text: "Add control"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    { type: "tap", label: "Tap" },
                                    { type: "dpad", label: "D-pad" },
                                    { type: "joystick", label: "Stick" },
                                    { type: "swipe", label: "Swipe" },
                                    { type: "fire", label: "Fire" }
                                ]

                                delegate: Rectangle {
                                    id: addChip

                                    required property var modelData

                                    Layout.fillWidth: true
                                    implicitHeight: 28
                                    radius: 7
                                    opacity: Keymap.available ? 1.0 : 0.45
                                    color: addMouse.containsMouse && Keymap.available
                                           ? Theme.surfaceHover
                                           : Theme.surfaceAlt
                                    border.color: Theme.border
                                    border.width: 1

                                    Text {
                                        anchors.centerIn: parent
                                        text: addChip.modelData.label
                                        color: Theme.textSecondary
                                        font.pixelSize: 10
                                        font.family: Theme.fontFamily
                                    }

                                    MouseArea {
                                        id: addMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Keymap.available
                                                     ? Qt.PointingHandCursor
                                                     : Qt.ArrowCursor
                                        onClicked: {
                                            if (Keymap.available)
                                                Keymap.addControl(addChip.modelData.type);
                                        }
                                    }
                                }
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
                                text: Keymap.selectedId === ""
                                      ? "No control selected"
                                      : Keymap.selectedControl.typeLabel + " · "
                                        + Keymap.selectedId
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                implicitWidth: 58
                                implicitHeight: 26
                                radius: 7
                                opacity: Keymap.selectedId !== "" && Keymap.available ? 1.0 : 0.45
                                color: deleteMouse.containsMouse && Keymap.selectedId !== ""
                                       ? Qt.rgba(0.97, 0.44, 0.44, 0.16)
                                       : Theme.surfaceAlt
                                border.color: Theme.border
                                border.width: 1

                                Text {
                                    anchors.centerIn: parent
                                    text: "Delete"
                                    color: Theme.danger
                                    font.pixelSize: 10
                                    font.family: Theme.fontFamily
                                }

                                MouseArea {
                                    id: deleteMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Keymap.selectedId !== "" && Keymap.available
                                                 ? Qt.PointingHandCursor
                                                 : Qt.ArrowCursor
                                    onClicked: {
                                        if (Keymap.selectedId !== "" && Keymap.available)
                                            Keymap.deleteSelected();
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            opacity: Keymap.selectedId === "" ? 0.45 : 1.0

                            Text {
                                text: "Size"
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                font.family: Theme.fontFamily
                            }

                            Slider {
                                Layout.fillWidth: true
                                enabled: Keymap.selectedId !== "" && Keymap.available
                                from: 0.03
                                to: 0.5
                                stepSize: 0.01
                                value: Keymap.selectedControl.w === undefined
                                       ? 0.08
                                       : Keymap.selectedControl.w
                                onMoved: {
                                    if (Keymap.selectedId === "")
                                        return;
                                    var w = Keymap.selectedControl.w;
                                    var h = Keymap.selectedControl.h;
                                    var ratio = (w === undefined || w <= 0) ? 1 : h / w;
                                    Keymap.resizeControl(Keymap.selectedId, value, value * ratio);
                                }
                            }

                            Text {
                                text: Math.round((Keymap.selectedControl.w === undefined
                                                  ? 0.08
                                                  : Keymap.selectedControl.w) * 100) + "%"
                                color: Theme.textMuted
                                font.pixelSize: 11
                                font.family: Theme.fontFamily
                            }
                        }

                        Text {
                            text: "Keys"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            enabled: Keymap.selectedId !== ""
                            opacity: Keymap.selectedId === "" ? 0.45 : 1.0

                            Repeater {
                                model: page.roles()

                                delegate: RowLayout {
                                    id: bindingRow

                                    required property string modelData

                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        text: bindingRow.modelData
                                        color: Theme.textMuted
                                        font.pixelSize: 11
                                        font.family: Theme.fontFamily
                                        Layout.preferredWidth: 64
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: 26
                                        radius: 7
                                        color: bindingMouse.containsMouse ? Theme.surfaceHover
                                                                          : Theme.surfaceAlt
                                        border.width: 1
                                        border.color: page.captureRole === bindingRow.modelData
                                                      ? Theme.accent
                                                      : Theme.border

                                        Text {
                                            anchors.centerIn: parent
                                            text: page.captureRole === bindingRow.modelData
                                                  ? "Press a key…"
                                                  : (page.bindingFor(bindingRow.modelData) === ""
                                                     ? "Unassigned"
                                                     : page.bindingFor(bindingRow.modelData))
                                            color: page.captureRole === bindingRow.modelData
                                                   ? Theme.accent
                                                   : (page.bindingFor(bindingRow.modelData) === ""
                                                      ? Theme.textMuted
                                                      : Theme.textPrimary)
                                            font.pixelSize: 11
                                            font.family: Theme.fontFamily
                                        }

                                        MouseArea {
                                            id: bindingMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: page.beginCapture(bindingRow.modelData)
                                        }
                                    }

                                    Rectangle {
                                        implicitWidth: 22
                                        implicitHeight: 26
                                        radius: 7
                                        color: clearMouse.containsMouse ? Theme.surfaceHover
                                                                        : "transparent"

                                        Text {
                                            anchors.centerIn: parent
                                            text: "×"
                                            color: Theme.textMuted
                                            font.pixelSize: 13
                                            font.family: Theme.fontFamily
                                        }

                                        MouseArea {
                                            id: clearMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                page.endCapture();
                                                Keymap.assignKey(bindingRow.modelData, "");
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: "Shooting mode"
                                color: Theme.textSecondary
                                font.pixelSize: 12
                                font.family: Theme.fontFamily
                                Layout.fillWidth: true
                            }

                            Text {
                                text: Keymap.shootingActivationKey + " / "
                                      + Keymap.shootingReleaseKey
                                color: Theme.textMuted
                                font.pixelSize: 11
                                font.family: Theme.fontFamily
                            }

                            Switch {
                                enabled: Keymap.available
                                checked: Keymap.shootingModeEnabled
                                onToggled: Keymap.setShootingMode(checked)
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: Keymap.status
                            color: Keymap.available ? Theme.textSecondary : Theme.danger
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: Keymap.findings.length > 0
                            text: "Findings"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }

                        Repeater {
                            model: Keymap.findings

                            delegate: Text {
                                id: findingRow

                                required property var modelData

                                Layout.fillWidth: true
                                text: "•  " + findingRow.modelData.text
                                color: findingRow.modelData.severity === "error"
                                       ? Theme.danger
                                       : Theme.warning
                                font.pixelSize: 10
                                font.family: Theme.fontFamily
                                wrapMode: Text.WordWrap
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: Keymap.storagePath
                            color: Theme.textMuted
                            font.pixelSize: 10
                            font.family: Theme.fontFamily
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }
        }
    }
}
