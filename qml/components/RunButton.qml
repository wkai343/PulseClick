pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as Impl
import PulseClick

Button {
    id: run
    required property ButtonChannel channel
    required property string shortcut
    readonly property string side: channel.right ? "右键" : "左键"
    readonly property bool waiting: channel.waitingForExit || channel.trayCountdown
    readonly property color ink: channel.running ? Style.dangerInk : Style.ink
    objectName: channel.right ? "runRight" : "runLeft"
    enabled: !channel.stopping
    padding: 0
    text: (waiting ? "取消" : channel.running ? "停止" : "启动") + side
    Accessible.name: text + " · " + detail.text + " " + shortcut
    ToolTip.text: Accessible.name
    ToolTip.delay: 500
    ToolTip.visible: hovered && shortcut.length > 0
    background: Rectangle {
        radius: 12
        border.color: run.visualFocus ? Style.text : "transparent"
        border.width: 2
        color: Style.buttonFill(run.channel.running, run.hovered, run.down)
        Behavior on color { ColorAnimation { duration: 100 } }
    }
    contentItem: Column {
        spacing: 2
        topPadding: Math.max(1, Math.round((height - caption.height - detail.height - spacing) / 2))
        Row {
            id: caption
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 7
            Rectangle {
                width: 13
                height: 13
                anchors.verticalCenter: parent.verticalCenter
                visible: run.channel.running
                radius: 3
                color: run.ink
            }
            Impl.IconImage {
                anchors.verticalCenter: parent.verticalCenter
                visible: !run.channel.running
                source: "../icons/play.svg"
                sourceSize: Qt.size(16, 16)
                color: run.ink
            }
            Text {
                id: actionLabel
                text: run.text
                font { family: Style.sans; weight: Font.Bold; pixelSize: 16 }
                color: run.ink
            }
            Text {
                visible: run.shortcut.length && width > 30
                width: Math.min(implicitWidth, Math.max(0, run.width - actionLabel.width - 56))
                elide: Text.ElideRight
                anchors.verticalCenter: parent.verticalCenter
                color: run.ink
                font { family: Style.latin; pixelSize: 12; weight: Font.DemiBold }
                text: run.shortcut
            }
        }
        Text {
            id: detail
            width: parent.width - 8
            anchors.horizontalCenter: parent.horizontalCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            font { family: Style.sans; weight: Font.Medium; pixelSize: 12 }
            color: run.ink
            opacity: 0.85
            text: {
                const c = run.channel
                if (run.waiting || c.stopping || c.error)
                    return c.status
                if (c.live) {
                    if (c.multiply && c.physical < c.threshold)
                        return "等待达标  " + c.physical + " / " + c.threshold
                    const count = c.generated + (c.multiply ? c.physical : 0)
                    return c.status + "  ·  " + count + " CPS"
                }
                return c.multiply ? c.factor + "× 倍增  ·  " + c.threshold + " CPS 触发"
                                  : "固定连点  ·  " + c.cps + " CPS"
            }
        }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
