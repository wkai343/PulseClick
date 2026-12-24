pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PulseClick

Popup {
    id: dialog
    required property HotkeySettings model
    property string warning: ""
    property bool dismissError: false
    readonly property bool hasError: !dismissError && model.error.length > 0
    readonly property bool recording: primary.listening || rightKey.listening || secondary.listening
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(476, parent.width - 28)
    height: Math.min(350, parent.height - 22)
    modal: true
    focus: true
    padding: 22
    closePolicy: recording ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { radius: 18; color: Style.surface; border.color: Style.border }
    Overlay.modal: Rectangle { color: Style.overlay }

    onAboutToShow: {
        model.editing = true
        primary.value = model.leftKey
        rightKey.value = model.rightKey
        secondary.value = model.stopKey
        warning = ""
        dismissError = false
    }
    onClosed: {
        primary.listening = false
        rightKey.listening = false
        secondary.listening = false
        model.cancel()
        model.editing = false
    }
    Connections {
        target: dialog.model
        function onApplied() { if (dialog.visible) dialog.close() }
    }

    component Action: Button {
        id: action
        property bool primaryButton: false
        Layout.preferredHeight: 40
        Layout.preferredWidth: 82
        font { family: Style.sans; pixelSize: 14; weight: Font.DemiBold }
        palette.buttonText: primaryButton ? Style.ink : Style.soft
        background: Rectangle {
            radius: 9
            color: action.primaryButton ? Style.buttonFill(false, action.hovered, action.down)
                                        : (action.hovered ? Style.hover : Style.inset)
            border.color: action.visualFocus ? Style.text : (action.primaryButton ? Style.accent : Style.border)
            opacity: action.enabled ? 1 : 0.55
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    component KeyEditor: RowLayout {
        id: editor
        required property string title
        required property string kind
        property bool listening: false
        property alias value: field.text
        enabled: !dialog.model.busy
        Layout.fillWidth: true
        spacing: 10
        Text {
            Layout.preferredWidth: 68
            text: editor.title
            font { family: Style.sans; pixelSize: 14; weight: Font.Medium }
            color: Style.text
        }
        TextField {
            id: field
            objectName: editor.kind + "Field"
            Accessible.name: editor.title
            Layout.fillWidth: true
            Layout.minimumWidth: 86
            Layout.preferredHeight: 42
            font { family: Style.latin; pixelSize: 14; weight: Font.Medium }
            placeholderText: editor.listening ? "" : "留空不绑定"
            placeholderTextColor: Style.muted
            leftPadding: 11
            rightPadding: 34
            color: editor.listening ? "transparent" : Style.system.text
            readOnly: editor.listening
            selectByMouse: !editor.listening
            selectionColor: Style.system.highlight
            selectedTextColor: Style.system.highlightedText
            maximumLength: 48
            background: Rectangle {
                radius: 9
                color: Style.inset
                border.color: field.activeFocus ? Style.accent : Style.border
            }
            onTextEdited: {
                dialog.warning = ""
                dialog.dismissError = true
            }
            onActiveFocusChanged: if (!activeFocus) editor.listening = false
            Keys.onShortcutOverride: function(event) { if (editor.listening) event.accepted = true }
            Keys.onPressed: function(event) {
                if (!editor.listening)
                    return
                event.accepted = true
                if (event.isAutoRepeat)
                    return
                if (event.key === Qt.Key_Escape) {
                    editor.listening = false
                    return
                }
                if ([Qt.Key_Shift, Qt.Key_Alt, Qt.Key_Meta, Qt.Key_Control, Qt.Key_AltGr].indexOf(event.key) >= 0)
                    return
                const name = dialog.model.record(event.key, event.modifiers)
                if (!name) {
                    dialog.warning = "无法识别这个按键，请换一个组合。"
                    return
                }
                field.text = name
                editor.listening = false
                dialog.warning = ""
                dialog.dismissError = true
                field.focus = false
            }
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 11
                anchors.verticalCenter: parent.verticalCenter
                color: Style.accentText
                font { family: Style.sans; pixelSize: 13 }
                visible: editor.listening
                text: "请按快捷键…"
            }
            ToolButton {
                id: clear
                objectName: editor.kind + "Clear"
                anchors.right: parent.right
                anchors.rightMargin: 2
                anchors.verticalCenter: parent.verticalCenter
                width: 30
                height: 32
                visible: field.text.length && !editor.listening
                icon.source: "../icons/close.svg"
                icon.width: 14
                icon.height: 14
                icon.color: Style.soft
                background: null
                Accessible.name: "清除按键"
                onClicked: {
                    field.clear()
                    dialog.warning = ""
                    dialog.dismissError = true
                }
            }
        }
        Action {
            objectName: editor.kind + "Record"
            text: editor.listening ? "取消" : "录制"
            Layout.preferredWidth: 66
            focusPolicy: Qt.NoFocus
            onClicked: {
                dialog.warning = ""
                editor.listening = !editor.listening
                field.deselect()
                field.forceActiveFocus()
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Text {
                Layout.fillWidth: true
                text: "快捷键设置"
                color: Style.text
                font { family: Style.sans; pixelSize: 20; weight: Font.Bold }
            }
            ToolButton {
                id: dismiss
                objectName: "closeShortcuts"
                Accessible.name: "关闭"
                icon.source: "../icons/close.svg"
                icon.width: 20
                icon.height: 20
                icon.color: Style.soft
                background: Rectangle { radius: 7; color: dismiss.hovered ? Style.hover : "transparent" }
                onClicked: dialog.close()
            }
        }
        KeyEditor {
            id: primary
            title: "左键启停"
            kind: "left"
        }
        KeyEditor {
            id: rightKey
            title: "右键启停"
            kind: "right"
        }
        KeyEditor {
            id: secondary
            title: "全部停止"
            kind: "stop"
        }
        Text {
            objectName: "keyNotice"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 36
            wrapMode: Text.Wrap
            font { family: Style.sans; pixelSize: 13 }
            color: dialog.warning || (dialog.hasError && !dialog.recording) ? Style.danger : Style.muted
            text: {
                if (dialog.warning)
                    return dialog.warning
                if (dialog.model.busy)
                    return "正在等待桌面授权，请在系统对话框中确认按键。"
                if (dialog.recording)
                    return "按下单键或组合键。按 Esc 取消录制。"
                if (dialog.hasError)
                    return dialog.model.error
                if (!primary.value.trim() && !rightKey.value.trim() && !secondary.value.trim())
                    return "点击「应用」后将停用所有快捷键。"
                if (dialog.model.globalEnabled) {
                    const keys = []
                    if (dialog.model.leftLabel)
                        keys.push("左键 " + dialog.model.leftLabel)
                    if (dialog.model.rightLabel)
                        keys.push("右键 " + dialog.model.rightLabel)
                    if (dialog.model.stopLabel)
                        keys.push("全部停止 " + dialog.model.stopLabel)
                    return "系统已分配  " + keys.join("  ·  ")
                }
                return "快捷键全局生效，留空不绑定。点击「应用」后按系统提示确认。"
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Action {
                objectName: "configureGlobal"
                Layout.preferredWidth: 108
                visible: dialog.model.configurable
                text: "系统改键"
                onClicked: dialog.model.configure()
            }
            Item { Layout.fillWidth: true }
            Action {
                text: "取消"
                onClicked: dialog.close()
            }
            Action {
                objectName: "saveShortcuts"
                Layout.preferredWidth: 100
                primaryButton: true
                enabled: !dialog.recording && !dialog.model.busy
                text: dialog.model.busy ? "授权中…" : "应用"
                onClicked: {
                    dialog.dismissError = false
                    dialog.warning = dialog.model.apply(primary.value, rightKey.value, secondary.value)
                }
            }
        }
    }
}
