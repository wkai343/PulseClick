import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PulseClick

Popup {
    id: popup
    required property ClickController backend
    property bool userInstalled: false
    property string pendingAction
    property bool busy: false
    readonly property bool uninstalling: busy && pendingAction === "uninstall"
    property string installMessage
    property bool installFailed: false
    onAboutToShow: userInstalled = backend.userInstalled()
    onClosed: {
        if (!busy)
            pendingAction = ""
    }
    function requestAction(action: string) {
        if (pendingAction !== action) {
            installMessage = ""
            installFailed = false
            pendingAction = action
            return
        }
        busy = true
        if (action === "uninstall")
            backend.uninstall()
        else
            backend.install()
    }
    Connections {
        target: popup.backend
        function onInstallationFinished(error: string) {
            popup.userInstalled = popup.backend.userInstalled()
            popup.installFailed = error.length > 0
            popup.installMessage = error || (popup.pendingAction === "uninstall"
                ? "已卸载并清除快捷键设置，预设已保留。当前程序仍在运行。"
                : "已安装。下次可从应用菜单打开 PulseClick 或 Mini。")
            popup.pendingAction = ""
            popup.busy = false
        }
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(520, parent.width - 40)
    height: Math.min(626, parent.height - 40)
    modal: true
    focus: true
    padding: 24
    closePolicy: uninstalling ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle {
        color: Style.surface
        radius: 18
        border.color: Style.border
    }
    Overlay.modal: Rectangle { color: Style.overlay }

    component Note: Text {
        width: parent.width
        wrapMode: Text.Wrap
        color: Style.soft
        font { family: Style.sans; pixelSize: 13 }
        lineHeight: 1.25
    }
    component Heading: Text {
        color: Style.text
        font { family: Style.sans; pixelSize: 15; weight: Font.DemiBold }
    }
    component ActionButton: Button {
        id: action
        property bool destructive: false
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.preferredHeight: 39
        font { family: Style.sans; pixelSize: 14; weight: Font.Medium }
        palette.buttonText: !enabled ? Style.muted : destructive ? Style.danger : Style.accentText
        background: Rectangle {
            color: Style.subtleFill(action.destructive, action.enabled && action.hovered)
            radius: 8
        }
    }
    contentItem: ColumnLayout {
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                color: Style.text
                text: "使用说明"
                font { family: Style.sans; pixelSize: 20; weight: Font.Bold }
            }
            ToolButton {
                id: dismiss
                objectName: "closeHelp"
                enabled: !popup.uninstalling
                icon.source: "../icons/close.svg"
                icon.color: Style.soft
                icon.width: 21
                icon.height: 21
                padding: 4
                Accessible.name: "关闭"
                background: Rectangle { radius: 7; color: dismiss.hovered ? Style.hover : "transparent" }
                onClicked: popup.close()
            }
        }
        Flickable {
            id: scroll
            clip: true
            Layout.fillHeight: true
            Layout.fillWidth: true
            contentWidth: width
            contentHeight: notes.height
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick
            ScrollBar.vertical: ScrollBar {
                policy: scroll.contentHeight > scroll.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }
            Column {
                id: notes
                width: scroll.width - 8
                spacing: 10
                Heading { text: "启动与停止" }
                Note {
                    text: "选中左键或右键编辑参数，底部两个按钮分别启停。可以同时点选两键，移出窗口后一起开始。操作一键不影响另一键。点击全部停止或在窗口聚焦时按 Esc 可停止两键并取消待启动任务。"
                }
                Heading { text: "配置预设" }
                Note {
                    text: "点击左上角的预设名称即可切换、另存、重命名或删除。每个预设自动保存两套参数，重置只影响当前编辑的按键。两键都停止后才可切换。各预设共用全局快捷键和 Mini 位置。"
                }
                Heading { text: "系统托盘" }
                Note {
                    text: (popup.backend.closeToTray ? "关闭窗口会停止任务并收起到托盘。"
                                                     : "关闭窗口会停止任务并退出。")
                        + "单击托盘图标打开主窗口，右击可切换预设、分键启停、全部停止、调整关闭行为或退出。托盘启动会留出 2 秒移动指针，期间可从菜单取消。若窗口已收起且没有全局快捷键，启动时会显示 Mini。"
                }
                Heading { text: "Mini 悬浮窗" }
                Note {
                    text: "点击右上角的悬浮窗图标或按 Ctrl+M 收起主窗口。指针移入 Mini 时，连点和倍增补点都会暂停，移出后自动继续。拖动左侧状态区可移动小窗，右击可切换屏幕角落。"
                }
                Note {
                    text: "上下两行分别控制左键和右键。点击方块按钮停止对应按键，点击全停可同时停止两键。手动停止的按键不会自动恢复。点击展开图标返回设置。"
                }
                Note {
                    text: "在 Mini 任意位置单击鼠标中键（按下滚轮），即可停止全部任务并"
                        + (popup.backend.closeToTray ? "收起到托盘。" : "退出程序。")
                }
                Heading { text: "固定连点与抖动" }
                Note {
                    text: "CPS 表示每秒点击次数，可设为 1–100。抖动在 ±0–50% 内随机改变间隔。例如设为 10 CPS、±20% 时，两次点击相隔 80 到 120 ms。"
                }
                Heading { text: "点击倍增" }
                Note {
                    text: "左右键独立统计最近 1 秒内各自的短按。按住超过 250 毫秒再松开不会触发补点。阈值可设为 1–30 CPS。达标的那次开始补点，2× 每次最多补 1 次，3× 最多补 2 次。抖动也作用于补点间隔。"
                }
                Note {
                    text: "合计上限可设为 1–100 CPS。该键最近 1 秒的手动点击和补点达到上限时，该键停止补点，手动点击始终保留。上限不高于阈值时不会补点。"
                }
                Heading { text: "全局快捷键" }
                Note {
                    objectName: "portalHelp"
                    text: "点击右上角的键盘图标，设置按键后点击「应用」，按桌面提示确认。快捷键由系统 Portal 管理，切到其他应用或 Mini 后仍可使用。留空的操作不绑定，清空三项再应用即可停用全部快捷键。快捷键会话意外断开时，两键都会停止。"
                }
                Note {
                    text: "部分桌面需要应用菜单条目才能识别 PulseClick。若提示未识别，可在下方安装到当前用户，再从应用菜单打开。"
                }
                Heading { text: "设备检查" }
                Note {
                    color: popup.backend.leftButton.error || popup.backend.rightButton.error ? Style.danger : Style.soft
                    text: popup.backend.platform
                        + "  ·  左键 " + (popup.backend.leftButton.error || popup.backend.leftButton.mouseCount + " 个可读接口")
                        + "  ·  右键 " + (popup.backend.rightButton.error || popup.backend.rightButton.mouseCount + " 个可读接口")
                }
                Note {
                    text: "需要读取实体鼠标事件并写入 /dev/uinput。连接新鼠标后重新启动连点即可。权限设置请参阅随附的 README。"
                }
            }
        }
        Text {
            objectName: "installMessage"
            Layout.fillWidth: true
            visible: text.length > 0
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font { family: Style.sans; pixelSize: 13 }
            color: popup.installFailed ? Style.danger : Style.soft
            text: popup.pendingAction === "uninstall"
                ? "将移除 ~/.local/bin/pulseclick、应用菜单和图标，清除全局快捷键，保留预设。"
                : popup.pendingAction === "install" ? "将安装或更新 ~/.local/bin/pulseclick，并添加应用菜单和 Mini 入口。"
                : popup.installMessage
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            ActionButton {
                objectName: "installUser"
                visible: popup.pendingAction !== "uninstall"
                text: popup.busy ? "正在安装…" : popup.pendingAction === "install" ? "确认安装"
                    : popup.userInstalled ? "安装或更新" : "安装到当前用户"
                enabled: !popup.backend.running && !popup.busy
                onClicked: popup.requestAction("install")
            }
            ActionButton {
                objectName: "uninstallUser"
                destructive: true
                visible: popup.userInstalled && popup.pendingAction !== "install"
                text: popup.busy ? "正在卸载…" : popup.pendingAction === "uninstall" ? "确认卸载" : "卸载"
                enabled: !popup.backend.running && !popup.busy
                onClicked: popup.requestAction("uninstall")
            }
            ActionButton {
                objectName: "retryDevices"
                text: popup.pendingAction ? "取消" : "重新检测设备"
                enabled: !popup.busy && (popup.pendingAction !== "" || !popup.backend.running)
                onClicked: {
                    if (popup.pendingAction) {
                        popup.pendingAction = ""
                        return
                    }
                    popup.backend.check()
                    scroll.contentY = Math.max(0, scroll.contentHeight - scroll.height)
                }
            }
        }
    }
}
