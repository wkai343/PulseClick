pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PulseClick

GridLayout {
    id: control
    required property string title
    required property int from
    required property int to
    required property int value
    required property string unit
    property bool signedValue: false
    property bool optional: false
    property bool active: true
    property bool stacked: false
    property bool showRange: true
    signal switched(bool checked)
    signal edited(int amount)
    columns: (stacked ? 2 : 3) + (optional ? 1 : 0)
    columnSpacing: width < 496 ? 10 : 22
    rowSpacing: 0
    Layout.fillHeight: false

    Text {
        Layout.row: 0
        Layout.column: 0
        Layout.fillWidth: control.stacked
        text: control.title
        color: Style.text
        font { family: Style.sans; pixelSize: 14; weight: Font.Medium }
        Layout.preferredWidth: control.width < 496 ? 66 : 82
    }
    Switch {
        id: enableSwitch
        Layout.row: 0
        Layout.column: 1
        objectName: control.objectName + "Switch"
        visible: control.optional
        checked: control.active
        Accessible.name: "启用" + control.title
        Layout.preferredWidth: 40
        Layout.preferredHeight: 42
        padding: 0
        onToggled: control.switched(checked)
        indicator: Rectangle {
            width: 40
            height: 23
            y: Math.round((enableSwitch.height - height) / 2)
            radius: 12
            color: enableSwitch.checked ? Style.accent : Style.disabled
            border.color: enableSwitch.visualFocus ? Style.text : "transparent"
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 17
                height: 17
                radius: 9
                x: enableSwitch.checked ? 20 : 3
                color: enableSwitch.checked ? Style.ink : Style.inset
                Behavior on x { NumberAnimation { duration: 100 } }
            }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
    Text {
        Layout.row: 0
        Layout.column: control.optional ? 2 : 1
        visible: !control.active
        Layout.fillWidth: true
        color: Style.muted
        text: "不限 · 开启后只限制补点"
        font { family: Style.sans; pixelSize: 13 }
    }
    Slider {
        id: bar
        visible: control.active
        objectName: control.objectName + "Slider"
        Accessible.name: control.title
        Layout.row: control.stacked ? 1 : 0
        Layout.column: control.stacked ? 0 : control.columns - 2
        Layout.columnSpan: control.stacked ? control.columns : 1
        Layout.fillWidth: true
        Layout.preferredHeight: 42
        leftPadding: 0
        rightPadding: 0
        from: control.from
        to: control.to
        value: control.value
        stepSize: 1
        snapMode: Slider.SnapAlways
        onMoved: control.edited(Math.round(value))
        background: Rectangle {
            x: bar.leftPadding
            y: Math.round(bar.height / 2 - height / 2)
            width: bar.availableWidth
            height: 5
            radius: 3
            color: Style.track
            Rectangle {
                width: parent.width * bar.visualPosition
                height: parent.height
                radius: 3
                color: Style.accent
            }
        }
        handle: Rectangle {
            x: bar.leftPadding + bar.visualPosition * (bar.availableWidth - width)
            y: Math.round((bar.height - height) / 2)
            implicitWidth: 18
            implicitHeight: 18
            radius: 10
            color: Style.buttonFill(false, bar.hovered, bar.pressed)
            border.color: bar.visualFocus ? Style.text : Style.surface
            border.width: 2
            Rectangle {
                anchors.centerIn: parent
                width: 30
                height: width
                radius: width / 2
                color: Style.alpha(Style.accent, 0.15)
                visible: bar.hovered || bar.pressed
            }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    Rectangle {
        id: editor
        visible: control.active
        Layout.row: 0
        Layout.column: control.columns - 1
        Layout.preferredWidth: control.width < 496 ? 136 : 160
        Layout.preferredHeight: 40
        color: Style.inset
        radius: 9
        border.color: entry.activeFocus ? Style.accent : Style.border
        component Adjust: Button {
            id: adjust
            required property int delta
            objectName: control.objectName + (delta > 0 ? "Plus" : "Minus")
            Accessible.name: (delta > 0 ? "增加" : "减少") + control.title
            enabled: delta > 0 ? control.value < control.to : control.value > control.from
            width: editor.width < 150 ? 30 : 36
            height: 36
            anchors.verticalCenter: parent.verticalCenter
            autoRepeat: true
            icon.source: delta > 0 ? "../icons/plus.svg" : "../icons/minus.svg"
            icon.color: enabled ? Style.soft : Style.disabled
            icon.width: 18
            icon.height: 18
            background: Rectangle {
                radius: 7
                color: adjust.down ? Style.selected : (adjust.hovered && adjust.enabled ? Style.hover : "transparent")
                border.color: adjust.visualFocus ? Style.accent : "transparent"
            }
            onClicked: control.edited(Math.min(control.to, Math.max(control.from, control.value + delta)))
            HoverHandler { cursorShape: parent.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        Adjust { delta: -1; anchors.left: parent.left; anchors.leftMargin: 2 }
        Adjust { delta: 1; anchors.right: parent.right; anchors.rightMargin: 2 }
        Row {
            anchors.centerIn: parent
            spacing: 4
            Text {
                visible: control.signedValue
                anchors.verticalCenter: parent.verticalCenter
                text: "±"
                font { family: Style.latin; pixelSize: 15 }
                color: Style.soft
            }
            TextField {
                id: entry
                objectName: control.objectName + "Input"
                Accessible.name: control.title + "数值"
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(20, contentWidth + 3)
                height: 32
                padding: 0
                topPadding: 0
                bottomPadding: 0
                font { family: Style.latin; pixelSize: 16; weight: Font.DemiBold }
                color: Style.system.text
                selectionColor: Style.system.highlight
                selectedTextColor: Style.system.highlightedText
                horizontalAlignment: TextInput.AlignHCenter
                verticalAlignment: TextInput.AlignVCenter
                inputMethodHints: Qt.ImhDigitsOnly
                maximumLength: String(control.to).length
                validator: IntValidator { bottom: 0; top: control.to }
                background: null
                text: String(control.value)
                function commit() {
                    const n = text.length ? parseInt(text, 10) : control.value
                    if (isFinite(n))
                        control.edited(Math.max(control.from, Math.min(n, control.to)))
                    text = Qt.binding(function() { return String(control.value) })
                }
                onActiveFocusChanged: {
                    if (activeFocus)
                        selectAll()
                    else
                        commit()
                }
                onAccepted: focus = false
                Keys.onEscapePressed: {
                    text = String(control.value)
                    focus = false
                }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: control.unit
                font { family: Style.latin; pixelSize: 12; weight: Font.Medium }
                color: Style.muted
            }
        }
    }

    component Endpoint: Text {
        visible: control.stacked && control.active && control.showRange
        Layout.row: 2
        color: Style.muted
        font { family: Style.latin; pixelSize: 12 }
    }
    Endpoint {
        Layout.column: 0
        text: control.from + " " + control.unit
    }
    Endpoint {
        Layout.column: control.columns - 1
        Layout.alignment: Qt.AlignRight
        text: (control.signedValue ? "±" : "") + control.to + " " + control.unit
    }
}
