pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as Impl
import QtQuick.Layouts
import PulseClick

ApplicationWindow {
    id: app
    required property ClickController backend
    readonly property HotkeySettings keys: backend.hotkeys
    readonly property ButtonChannel current: backend.current
    readonly property ButtonChannel leftSide: backend.leftButton
    readonly property ButtonChannel rightSide: backend.rightButton
    readonly property bool pendingStart: leftSide.waitingForExit || rightSide.waitingForExit
    readonly property bool countdown: leftSide.trayCountdown || rightSide.trayCountdown
    readonly property bool activeRun: leftSide.live || rightSide.live
    readonly property string deviceError: leftSide.error || rightSide.error
    readonly property bool compact: width < 590
    readonly property int margin: compact ? 18 : Math.max(30, Math.round(width * 0.04))
    readonly property int defaultHeight: 680
    width: 720
    height: defaultHeight
    minimumWidth: 440
    minimumHeight: 460
    visible: true
    color: Style.bg
    title: "PulseClick · Wayland 连点器"
    font.family: Style.sans
    font.pixelSize: 14
    palette.windowText: Style.text
    palette.window: Style.bg
    palette.base: Style.inset
    palette.text: Style.system.text
    palette.buttonText: Style.text
    palette.highlight: Style.system.highlight
    palette.highlightedText: Style.system.highlightedText
    palette.toolTipBase: Style.surface
    palette.toolTipText: Style.text
    palette.mid: Style.disabled
    palette.dark: Style.muted

    onVisibleChanged: {
        if (!visible) {
            presets.close()
            shortcuts.close()
            help.close()
        }
    }

    function toggleRun(right: bool) {
        // Commit a numeric field before taking the worker's settings snapshot.
        content.forceActiveFocus()
        backend.toggle(right)
    }

    function enterMini() {
        content.forceActiveFocus()
        backend.showMini()
    }
    Shortcut {
        sequence: "Ctrl+M"
        enabled: !help.visible && !app.keys.editing
        autoRepeat: false
        onActivated: app.enterMini()
    }

    component Tool: ToolButton {
        id: tool
        required property string label
        Accessible.name: label
        icon.width: 20
        icon.height: 20
        icon.color: hovered ? Style.text : Style.muted
        implicitWidth: 34
        implicitHeight: 34
        background: Rectangle {
            radius: 9
            color: tool.hovered ? Style.hover : "transparent"
            border.color: tool.visualFocus ? Style.accent : "transparent"
        }
        ToolTip.text: label
        ToolTip.visible: hovered && enabled
        ToolTip.delay: 500
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    Flickable {
        id: page
        objectName: "page"
        // Compress spacing before taking space away from the controls.
        readonly property bool compactSpacing: height < app.defaultHeight
        readonly property bool inlinePreview: height < 620
        readonly property bool compactChoices: height < 550
        readonly property int extraHeight: Math.max(0, height - app.defaultHeight)
        readonly property int gap: compactChoices ? 8 : compactSpacing ? 10
                                 : Math.min(32, Math.max(app.current.multiply ? 14 : 21,
                                                         14 + Math.round(extraHeight / 16)))
        readonly property int inset: compactChoices ? 10 : Math.min(app.margin, Math.round(gap * 1.4))
        readonly property bool stackSliders: (inlinePreview || height >= 900) && !app.current.multiply
        anchors.fill: parent
        contentWidth: width
        contentHeight: content.height + 2 * inset
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        interactive: contentHeight > height
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: content
            width: Math.min(page.width - 2 * app.margin, 1200)
            height: Math.max(implicitHeight, page.height - 2 * page.inset)
            x: Math.round((page.width - width) / 2)
            y: page.inset
            spacing: page.gap

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 38
                spacing: app.compact ? 6 : 10
                Rectangle {
                    Layout.preferredHeight: 35
                    Layout.preferredWidth: 35
                    radius: 11
                    color: Style.accent
                    Impl.IconImage {
                        anchors.fill: parent
                        source: "icons/pulse.svg"
                        color: Style.ink
                    }
                }
                Text {
                    visible: app.width >= 640
                    text: "PulseClick"
                    font { family: Style.latin; pixelSize: 23; weight: Font.Bold; letterSpacing: -0.7 }
                    color: Style.text
                }
                Button {
                    id: presetPicker
                    objectName: "presetPicker"
                    readonly property bool compact: width < 110
                    Layout.leftMargin: app.compact ? 0 : 6
                    Layout.preferredHeight: 34
                    Layout.fillWidth: true
                    Layout.preferredWidth: Math.min(160, nameLabel.implicitWidth + 66)
                    Layout.maximumWidth: Layout.preferredWidth
                    Layout.minimumWidth: 76
                    leftPadding: 10
                    rightPadding: 9
                    enabled: !app.backend.running
                    text: app.backend.presetNames[app.backend.presetIndex] || ""
                    Accessible.name: "配置预设 · " + text
                    ToolTip.text: Accessible.name
                    ToolTip.visible: hovered && enabled
                    ToolTip.delay: 500
                    background: Rectangle {
                        radius: 9
                        color: presetPicker.hovered ? Style.hover : Style.surface
                        border.color: presetPicker.visualFocus ? Style.accent : Style.border
                    }
                    contentItem: RowLayout {
                        spacing: 6
                        Impl.IconImage {
                            visible: !presetPicker.compact
                            source: "icons/presets.svg"
                            sourceSize: Qt.size(16,16)
                            color: Style.accentText
                        }
                        Text {
                            id: nameLabel
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            color: Style.soft
                            text: presetPicker.text
                            textFormat: Text.PlainText
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            font { family: Style.sans; pixelSize: 13; weight: Font.Medium }
                        }
                        Impl.IconImage {
                            visible: presetPicker.enabled || !presetPicker.compact
                            source: "icons/chevron.svg"
                            sourceSize: Qt.size(12,12)
                            color: Style.soft
                        }
                    }
                    onClicked: {
                        content.forceActiveFocus()
                        presets.open()
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
                Item { Layout.fillWidth: true }
                Rectangle {
                    implicitWidth: 7
                    implicitHeight: 7
                    radius: 4
                    color: app.deviceError ? Style.danger
                         : (app.pendingStart || app.countdown) ? Style.warn : Style.accent
                }
                Text {
                    id: status
                    objectName: "status"
                    Layout.leftMargin: -3
                    text: {
                        if (app.leftSide.running && app.rightSide.running) {
                            if (app.leftSide.live && app.rightSide.live)
                                return "双键运行中"
                            if (app.activeRun)
                                return app.leftSide.live ? "左键运行中" : "右键运行中"
                            return app.leftSide.stopping || app.rightSide.stopping ? "停止中" : "双键待启动"
                        }
                        if (app.backend.running)
                            return app.leftSide.running ? "左键 · " + app.leftSide.status
                                                        : "右键 · " + app.rightSide.status
                        if (app.deviceError)
                            return "设备异常"
                        return (app.compact || app.backend.platform === "offscreen" ? "" : app.backend.platform + "  ·  ") + "就绪"
                    }
                    font { family: Style.sans; pixelSize: 13; weight: Font.Medium }
                    color: app.activeRun ? Style.accentText : Style.soft
                }
                Rectangle {
                    Layout.leftMargin: 5
                    Layout.rightMargin: 1
                    implicitWidth: 1
                    implicitHeight: 18
                    color: Style.border
                }
                Tool {
                    objectName: "shortcuts"
                    label: "快捷键设置"
                    enabled: !app.backend.running
                    icon.source: "icons/keyboard.svg"
                    icon.color: app.keys.globalEnabled ? Style.accentText : (hovered ? Style.text : Style.muted)
                    onClicked: {
                        content.forceActiveFocus()
                        shortcuts.open()
                    }
                }
                Tool {
                    Layout.leftMargin: -6
                    objectName: "openMini"
                    label: "迷你悬浮窗  Ctrl+M"
                    icon.source: "icons/mini.svg"
                    onClicked: app.enterMini()
                }
                Tool {
                    Layout.leftMargin: -6
                    objectName: "restore"
                    label: app.backend.right ? "重置右键参数" : "重置左键参数"
                    icon.source: "icons/reset.svg"
                    enabled: !app.current.running
                    onClicked: {
                        content.forceActiveFocus()
                        app.backend.reset()
                    }
                }
                Tool {
                    objectName: "help"
                    Layout.leftMargin: -6
                    label: "使用说明"
                    icon.source: "icons/help.svg"
                    onClicked: help.open()
                }
            }

            Rhythm {
                Layout.fillWidth: true
                Layout.preferredHeight: page.inlinePreview
                    ? Math.min(64, 44 + Math.round((page.height - app.minimumHeight) / 6))
                    : Math.max(app.current.multiply ? 126 : 148, 126 + Math.round(page.extraHeight / 3))
                backend: app.current
                condensed: page.inlinePreview
            }

            Rectangle {
                id: panel
                readonly property int padding: page.compactSpacing ? page.gap + 2 : Math.max(16, page.gap - 2)
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: settings.implicitHeight + 2 * padding
                color: Style.surface
                border.color: Style.border
                radius: 17
                ColumnLayout {
                    id: settings
                    anchors.fill: parent
                    anchors.margins: panel.padding
                    anchors.leftMargin: app.compact ? 15 : Math.max(24, page.gap)
                    anchors.rightMargin: anchors.leftMargin
                    spacing: page.compactSpacing ? page.gap - 2 : app.current.multiply ? 12 : 16
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: false
                        spacing: app.compact ? 14 : 24
                        Choice {
                            objectName: "button"
                            compact: page.compactChoices
                            Layout.fillWidth: true
                            title: "编辑按键"
                            first: "左键"
                            second: "右键"
                            firstIcon: Qt.resolvedUrl("icons/left.svg")
                            secondIcon: Qt.resolvedUrl("icons/right.svg")
                            secondActive: app.backend.right
                            onChosen: function(value) {
                                content.forceActiveFocus()
                                app.backend.right = value
                            }
                        }
                        Choice {
                            objectName: "mode"
                            compact: page.compactChoices
                            Layout.fillWidth: true
                            title: app.backend.right ? "右键模式" : "左键模式"
                            enabled: !app.current.running
                            opacity: enabled ? 1 : 0.65
                            first: "固定连点"
                            second: "点击倍增"
                            firstIcon: Qt.resolvedUrl("icons/loop.svg")
                            secondIcon: Qt.resolvedUrl("icons/boost.svg")
                            secondActive: app.current.multiply
                            onChosen: function(value) { app.current.multiply = value }
                        }
                    }
                    Rectangle {
                        visible: !page.compactChoices
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Style.border
                    }
                    Parameter {
                        objectName: "rate"
                        stacked: page.stackSliders
                        showRange: !page.inlinePreview
                        enabled: !app.current.running
                        opacity: enabled ? 1 : 0.65
                        Layout.fillWidth: true
                        title: app.current.multiply ? "检测阈值" : "点击频率"
                        from: 1
                        to: app.current.multiply ? 30 : 100
                        value: app.current.multiply ? app.current.threshold : app.current.cps
                        unit: "CPS"
                        onEdited: function(value) {
                            if (app.current.multiply)
                                app.current.threshold = value
                            else
                                app.current.cps = value
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 38
                        enabled: !app.current.running
                        opacity: enabled ? 1 : 0.65
                        spacing: app.compact ? 10 : 22
                        visible: app.current.multiply
                        Text {
                            Layout.preferredWidth: settings.width < 496 ? 66 : 82
                            text: "点击倍率"
                            font { family: Style.sans; pixelSize: 14; weight: Font.Medium }
                            color: Style.text
                        }
                        RowLayout {
                            spacing: 9
                            Layout.fillWidth: true
                            Repeater {
                                model: 4
                                delegate: Button {
                                    id: ratio
                                    required property int index
                                    readonly property bool selected: app.current.factor === index + 2
                                    objectName: "factor" + (index + 2)
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Layout.preferredHeight: 36
                                    text: (index + 2) + "×"
                                    font { family: Style.latin; pixelSize: 15; weight: Font.DemiBold }
                                    palette.buttonText: selected ? Style.accentText : Style.soft
                                    Accessible.checkable: true
                                    Accessible.checked: selected
                                    background: Rectangle {
                                        radius: 8
                                        color: ratio.selected ? Style.selected : (ratio.hovered ? Style.hover : Style.inset)
                                        border.color: ratio.visualFocus ? Style.accent : (ratio.selected ? Style.selectedBorder : Style.border)
                                    }
                                    onClicked: app.current.factor = index + 2
                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                }
                            }
                        }
                    }
                    Parameter {
                        objectName: "limit"
                        enabled: !app.current.running
                        opacity: enabled ? 1 : 0.65
                        Layout.fillWidth: true
                        visible: app.current.multiply
                        title: "合计上限"
                        optional: true
                        active: app.current.limitEnabled
                        from: 1
                        to: 100
                        value: app.current.limit
                        unit: "CPS"
                        onSwitched: function(checked) { app.current.limitEnabled = checked }
                        onEdited: function(value) { app.current.limit = value }
                    }
                    Parameter {
                        objectName: "jitter"
                        stacked: page.stackSliders
                        showRange: !page.inlinePreview
                        enabled: !app.current.running
                        opacity: enabled ? 1 : 0.65
                        Layout.fillWidth: true
                        title: "间隔抖动"
                        from: 0
                        to: 50
                        value: app.current.jitter
                        unit: "%"
                        signedValue: true
                        onEdited: function(value) { app.current.jitter = value }
                    }
                }
            }

            Column {
                Layout.fillWidth: true
                spacing: page.compactSpacing ? page.gap - 2 : Math.max(12, Math.round(page.gap / 2))
                RowLayout {
                    width: parent.width
                    height: page.compactSpacing ? 46 + page.gap : Math.max(62, 44 + page.gap)
                    spacing: app.compact ? 8 : 12
                    RunButton {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        channel: app.leftSide
                        shortcut: app.keys.leftLabel
                        onClicked: app.toggleRun(false)
                    }
                    RunButton {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        channel: app.rightSide
                        shortcut: app.keys.rightLabel
                        onClicked: app.toggleRun(true)
                    }
                    Button {
                        id: allStop
                        objectName: "stopAll"
                        Layout.preferredWidth: app.compact ? 84 : 114
                        Layout.fillHeight: true
                        enabled: app.backend.running
                        text: "全部停止"
                        font { family: Style.sans; pixelSize: 15; weight: Font.DemiBold }
                        palette.buttonText: enabled ? Style.danger : Style.muted
                        Accessible.name: "全部停止"
                        background: Rectangle {
                            radius: 12
                            color: allStop.enabled ? Style.subtleFill(true, allStop.hovered) : Style.surface
                            border.color: allStop.visualFocus ? Style.text : allStop.enabled ? Style.dangerBorder : Style.border
                        }
                        onClicked: app.backend.stop()
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
                Text {
                    objectName: "hint"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    color: app.deviceError ? Style.danger : Style.muted
                    font { family: Style.sans; pixelSize: app.compact ? 12 : 13 }
                    wrapMode: Text.Wrap
                    text: {
                        if (app.backend.stoppedForShortcut)
                            return "全局快捷键已失效，任务已全部停止"
                        if (app.deviceError)
                            return (app.leftSide.error ? "左键 · " : "右键 · ") + app.deviceError + "  ·  查看说明"
                        if (app.keys.busy)
                            return "正在等待系统确认全局快捷键"
                        if (app.pendingStart)
                            return "移出窗口后启动   ·   可同时选择左右键，再点一次取消"
                        if (app.countdown)
                            return "请将指针移到目标上   ·   可从托盘取消启动"
                        if (app.leftSide.message || app.rightSide.message)
                            return app.leftSide.message ? "左键 · " + app.leftSide.message : "右键 · " + app.rightSide.message
                        const stop = app.keys.stopLabel ? "按 " + app.keys.stopLabel + " 全部停止" : "窗口聚焦时按 Esc 全部停止"
                        if (app.backend.running)
                            return "左右键可单独启停   ·   " + stop
                        if (app.keys.error && !app.keys.globalEnabled)
                            return "全局快捷键未生效   ·   点击右上角键盘图标查看"
                        if (app.current.multiply && app.current.limitEnabled && app.current.limit <= app.current.threshold)
                            return "上限不高于阈值，只保留手动点击。提高上限即可补点。"
                        if (app.leftSide.total || app.rightSide.total)
                            return "上次发送   左键 " + app.leftSide.total + " 次  ·  右键 " + app.rightSide.total + " 次   ·   " + stop
                        return "移出窗口后启动   ·   " + stop
                    }
                    TapHandler {
                        enabled: !!app.deviceError
                        onTapped: help.open()
                    }
                }
            }
        }
    }
    PresetDialog {
        id: presets
        backend: app.backend
    }
    ShortcutDialog {
        id: shortcuts
        objectName: "keyDialog"
        model: app.keys
    }
    Help {
        id: help
        objectName: "guide"
        backend: app.backend
    }
}
