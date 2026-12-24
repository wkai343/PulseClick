pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import PulseClick

Window {
    id: mini
    required property ClickController backend
    property bool layered: false
    readonly property bool nativeDrag: !layered && backend.platform === "Wayland"
    property var dragOrigin: null
    readonly property bool dragging: dragOrigin !== null
    onVisibleChanged: if (!visible) drag.finish()
    objectName: "miniWindow"
    title: "PulseClick Mini"
    visible: false
    width: 330
    height: 116
    minimumWidth: 330
    maximumWidth: 330
    minimumHeight: 116
    maximumHeight: 116
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"

    Shortcut {
        sequence: "Ctrl+M"
        autoRepeat: false
        onActivated: mini.backend.showMain()
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: 16
        border.color: mini.backend.running ? Style.selectedBorder : Style.border
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: mini.backend.running ? Style.selected : Style.surface }
            GradientStop { position: 1; color: Style.bg }
        }
    }

    Grid {
        columns: 2
        spacing: 3
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        Repeater {
            model: 6
            delegate: Rectangle {
                width: 3
                height: 3
                radius: 2
                color: drag.containsMouse ? Style.accentText : Style.disabled
            }
        }
    }

    component Lane: Item {
        id: lane
        required property ButtonChannel channel
        readonly property string suffix: channel.right ? "Right" : "Left"
        readonly property bool boost: channel.multiply
        readonly property bool waiting: channel.live && boost && channel.physical < channel.threshold
        readonly property color signalColor: channel.error ? Style.danger
             : channel.paused || channel.waitingForExit || channel.trayCountdown || waiting ? Style.warn
             : channel.live ? Style.accentText : Style.soft
        width: 276
        height: 54
        Column {
            x: 32
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3
            Row {
                spacing: 7
                Rectangle {
                    width: 8
                    height: width
                    radius: 4
                    color: lane.signalColor
                    anchors.verticalCenter: parent.verticalCenter
                    Rectangle {
                        anchors.centerIn: parent
                        width: 14
                        height: width
                        radius: 7
                        color: lane.signalColor
                        opacity: 0.13
                    }
                }
                Text {
                    objectName: "miniState" + lane.suffix
                    text: lane.channel.status
                    font { family: Style.sans; pixelSize: 14; weight: Font.DemiBold }
                    color: lane.channel.running || lane.channel.error ? lane.signalColor : Style.text
                }
            }
            Text {
                objectName: "miniMode" + lane.suffix
                text: (lane.channel.right ? "右键" : "左键") + " · " + (lane.boost ? lane.channel.factor + "× 倍增" : "固定")
                font { family: Style.sans; pixelSize: 12 }
                color: Style.soft
            }
        }

        Rectangle {
            x: 123
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 34
            color: Style.border
        }

        Column {
            x: 130
            width: 102
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 5
                Text {
                    id: rate
                    objectName: "miniRate" + lane.suffix
                    font { family: Style.latin; pixelSize: 23; weight: Font.DemiBold }
                    color: Style.text
                    text: {
                        if (lane.channel.error)
                            return "–"
                        if (lane.channel.paused)
                            return "0"
                        if (!lane.channel.live)
                            return String(lane.boost ? lane.channel.threshold : lane.channel.cps)
                        if (lane.waiting)
                            return String(lane.channel.physical)
                        return String(lane.channel.generated + (lane.boost ? lane.channel.physical : 0))
                    }
                }
                Text {
                    anchors.baseline: rate.baseline
                    font { family: Style.latin; pixelSize: 11; weight: Font.DemiBold }
                    text: "CPS"
                    color: Style.accentText
                }
            }
            Text {
                width: parent.width
                objectName: "miniDetail" + lane.suffix
                font { family: Style.sans; pixelSize: 11 }
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                color: Style.muted
                text: {
                    if (lane.channel.error || lane.channel.message)
                        return "展开查看"
                    if (lane.channel.paused)
                        return "移出后继续"
                    if (!lane.channel.live)
                        return lane.boost ? "触发阈值" : "目标频率"
                    if (lane.waiting)
                        return "手速 " + lane.channel.physical + " / " + lane.channel.threshold
                    if (lane.boost)
                        return "手动 " + lane.channel.physical + "  补 " + lane.channel.generated
                    return "累计 " + lane.channel.total + " 次"
                }
            }
        }

        Button {
            id: run
            objectName: "miniRun" + lane.suffix
            x: 234
            anchors.verticalCenter: parent.verticalCenter
            width: 38
            height: 38
            enabled: !lane.channel.stopping
            Accessible.name: (lane.channel.running ? "停止" : "启动") + (lane.channel.right ? "右键" : "左键")
            icon.source: lane.channel.running ? "icons/stop.svg" : "icons/play.svg"
            icon.width: 17
            icon.height: 17
            icon.color: lane.channel.running ? Style.dangerInk : Style.ink
            background: Rectangle {
                radius: 12
                color: Style.buttonFill(lane.channel.running, run.hovered, run.down)
                border.color: run.visualFocus ? Style.text : "transparent"
            }
            onClicked: mini.backend.toggle(lane.channel.right)
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }
    }

    Lane { y: 4; channel: mini.backend.leftButton }
    Lane { y: 58; channel: mini.backend.rightButton }
    Rectangle { x: 28; y: 57; width: 244; height: 1; color: Style.border }
    Rectangle { x: 281; y: 14; width: 1; height: 88; color: Style.border }

    MouseArea {
        id: drag
        objectName: "miniGrip"
        width: 226
        height: parent.height
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        property point heldAt
        function pointer(mouse) {
            return mini.layered ? Qt.point(mouse.x, mouse.y) : mapToGlobal(mouse.x, mouse.y)
        }
        function finish() {
            if (mini.dragging) {
                mini.dragOrigin = null
                mini.backend.saveMiniPosition()
            }
        }
        onPressed: function(mouse) {
            if (mouse.button !== Qt.LeftButton)
                return
            if (mini.nativeDrag)
                mini.startSystemMove()
            else
                heldAt = pointer(mouse)
        }
        onPositionChanged: function(mouse) {
            if (!(pressedButtons & Qt.LeftButton) || mini.nativeDrag)
                return
            const pos = pointer(mouse)
            const dx = Math.round(pos.x - heldAt.x)
            const dy = Math.round(pos.y - heldAt.y)
            if (!mini.dragging) {
                if (!dx && !dy)
                    return
                mini.dragOrigin = mini.backend.miniMargins
            }
            mini.backend.moveMini(mini.dragOrigin, dx, dy)
        }
        onReleased: function(mouse) {
            if (mouse.button === Qt.LeftButton)
                finish()
        }
        onCanceled: finish()
        onClicked: function(mouse) {
            if (mouse.button === Qt.RightButton && !mini.nativeDrag && !mini.dragging)
                mini.backend.nextCorner()
        }
        onDoubleClicked: function(mouse) {
            if (mouse.button === Qt.LeftButton)
                mini.backend.showMain()
        }
    }

    ToolButton {
        id: expand
        objectName: "miniExpand"
        x: 287
        y: 12
        width: 36
        height: 38
        Accessible.name: "展开主窗口"
        icon.source: "icons/expand.svg"
        icon.color: hovered ? Style.text : Style.soft
        icon.width: 18
        icon.height: 18
        background: Rectangle {
            radius: 10
            color: expand.hovered ? Style.hover : "transparent"
            border.color: expand.visualFocus ? Style.accent : "transparent"
        }
        onClicked: mini.backend.showMain()
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
    Button {
        id: stopBoth
        objectName: "miniStopAll"
        x: 286
        y: 66
        width: 38
        height: 38
        padding: 0
        text: "全停"
        enabled: mini.backend.running
        Accessible.name: "全部停止"
        font { family: Style.sans; pixelSize: 13; weight: Font.DemiBold }
        palette.buttonText: enabled ? Style.danger : Style.muted
        background: Rectangle {
            radius: 10
            color: stopBoth.enabled ? Style.subtleFill(true, stopBoth.hovered) : Style.surface
            border.color: stopBoth.visualFocus ? Style.text : "transparent"
        }
        onClicked: mini.backend.stop()
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    // Handle middle clicks before the controls underneath can grab them.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.MiddleButton
        onClicked: mini.close()
    }
}
