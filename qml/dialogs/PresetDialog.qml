pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PulseClick

Popup {
    id: dialog
    required property ClickController backend
    property string page: "list"
    property string warning: ""
    readonly property string current: backend.presetNames[backend.presetIndex] || ""
    readonly property bool listing: page === "list"
    readonly property bool deleting: page === "delete"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(458, parent.width - 32)
    height: listing ? Math.min(parent.height - 36, 170 + 92 * backend.presetNames.length) : 246
    modal: true
    focus: true
    padding: 22
    background: Rectangle { radius: 18; color: Style.surface; border.color: Style.border }
    Overlay.modal: Rectangle { color: Style.overlay }
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onAboutToShow: {
        backend.hotkeys.editing = true
        page = "list"
    }
    onOpened: list.positionViewAtIndex(backend.presetIndex, ListView.Contain)
    onClosed: backend.hotkeys.editing = false

    function edit(action: string) {
        warning = ""
        page = action
        if (!deleting) {
            nameField.text = action === "rename" ? current : ""
            nameField.forceActiveFocus()
            nameField.selectAll()
        }
    }

    function confirm() {
        if (deleting)
            backend.deletePreset()
        else if (page === "copy")
            warning = backend.copyPreset(nameField.text)
        else
            warning = backend.renamePreset(nameField.text)
        if (!warning)
            close()
    }

    component Action: Button {
        id: btn
        property bool primary: false
        property bool destructive: false
        Layout.preferredHeight: 40
        Layout.preferredWidth: primary ? 105 : 82
        font { family: Style.sans; pixelSize: 14; weight: Font.DemiBold }
        palette.buttonText: primary ? (destructive ? Style.dangerInk : Style.ink)
                                    : destructive ? Style.danger : Style.soft
        opacity: enabled ? 1 : 0.45
        background: Rectangle {
            radius: 9
            color: btn.primary ? Style.buttonFill(btn.destructive, btn.hovered, btn.down)
                               : btn.hovered ? Style.hover : Style.inset
            border.color: btn.visualFocus ? Style.text : btn.primary ? "transparent" : Style.border
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Text {
                Layout.fillWidth: true
                text: dialog.listing ? "配置预设" : dialog.deleting ? "删除预设"
                      : dialog.page === "copy" ? "另存为新预设" : "重命名预设"
                color: Style.text
                font { family: Style.sans; pixelSize: 20; weight: Font.Bold }
            }
            ToolButton {
                id: dismiss
                objectName: "closePresets"
                Accessible.name: "关闭"
                icon.source: "../icons/close.svg"
                icon.color: Style.soft
                icon.width: 20
                icon.height: 20
                padding: 4
                background: Rectangle { radius: 7; color: dismiss.hovered ? Style.hover : "transparent" }
                onClicked: dialog.close()
            }
        }
        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Style.soft
            font { family: Style.sans; pixelSize: 13 }
            text: dialog.listing ? "左右键参数一起保存。切换预设后保持待机。"
                : dialog.deleting ? "确定删除「" + dialog.current + "」？此操作无法撤销。"
                : dialog.page === "copy" ? "复制当前左右键参数，保存后切换到新预设。"
                : "为当前预设输入新名称。"
        }
        ListView {
            id: list
            visible: dialog.listing
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            model: dialog.visible ? dialog.backend.presetNames : []
            currentIndex: dialog.backend.presetIndex
            ScrollBar.vertical: ScrollBar {}
            delegate: Button {
                id: choice
                required property string modelData
                required property int index
                readonly property bool selected: index === dialog.backend.presetIndex
                objectName: "preset" + index
                width: list.width - (list.contentHeight > list.height ? 12 : 0)
                height: 84
                leftPadding: 14
                rightPadding: 14
                Accessible.name: modelData
                Accessible.checkable: true
                Accessible.checked: selected
                background: Rectangle {
                    radius: 10
                    color: choice.selected ? Style.selected : choice.hovered ? Style.hover : Style.inset
                    border.color: choice.visualFocus ? Style.accent : choice.selected ? Style.selectedBorder : Style.border
                }
                contentItem: RowLayout {
                    ColumnLayout {
                        spacing: 2
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Text {
                            Layout.fillWidth: true
                            text: choice.modelData
                            textFormat: Text.PlainText
                            color: choice.selected ? Style.accentText : Style.text
                            font { family: Style.sans; pixelSize: 15; weight: Font.DemiBold }
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: dialog.backend.presetSummary(choice.index)
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                            color: Style.muted
                            font { family: Style.sans; pixelSize: 12 }
                            elide: Text.ElideRight
                        }
                    }
                    Text {
                        visible: choice.selected
                        text: "当前"
                        color: Style.accentText
                        font { family: Style.sans; pixelSize: 12; weight: Font.Medium }
                    }
                }
                onClicked: {
                    dialog.backend.selectPreset(index)
                    dialog.close()
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
        TextField {
            id: nameField
            objectName: "presetNameInput"
            Accessible.name: "预设名称"
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            visible: !dialog.listing && !dialog.deleting
            placeholderText: "预设名称"
            maximumLength: 24
            selectByMouse: true
            color: Style.system.text
            placeholderTextColor: Style.muted
            selectionColor: Style.system.highlight
            selectedTextColor: Style.system.highlightedText
            leftPadding: 12
            font { family: Style.sans; pixelSize: 14 }
            background: Rectangle {
                color: Style.inset
                radius: 9
                border.color: nameField.activeFocus ? Style.accent : Style.border
            }
            onTextEdited: dialog.warning = ""
            onAccepted: dialog.confirm()
        }
        Text {
            objectName: "presetWarning"
            visible: !dialog.listing
            Layout.fillWidth: true
            Layout.fillHeight: true
            text: dialog.warning
            font { family: Style.sans; pixelSize: 13 }
            color: Style.danger
        }
        RowLayout {
            spacing: 9
            Action {
                objectName: "renamePreset"
                visible: dialog.listing
                text: "重命名"
                onClicked: dialog.edit("rename")
            }
            Action {
                objectName: "deletePreset"
                visible: dialog.listing
                enabled: dialog.backend.presetNames.length > 1
                text: "删除"
                destructive: true
                onClicked: dialog.edit("delete")
            }
            Item { Layout.fillWidth: true }
            Action {
                objectName: "cancelPreset"
                visible: !dialog.listing
                text: "取消"
                onClicked: dialog.page = "list"
            }
            Action {
                objectName: "savePreset"
                text: dialog.listing ? "另存为…" : dialog.deleting ? "确认删除" : "保存"
                primary: true
                destructive: dialog.deleting
                onClicked: dialog.listing ? dialog.edit("copy") : dialog.confirm()
            }
        }
    }
}
