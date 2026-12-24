pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PulseClick

Item {
    id: group
    required property string title
    required property string first
    required property string second
    required property url firstIcon
    required property url secondIcon
    required property bool secondActive
    property bool compact: false
    signal chosen(bool rightOption)
    implicitHeight: compact ? 44 : 82
    implicitWidth: 270

    Text {
        visible: !group.compact
        color: Style.soft
        text: group.title
        font { family: Style.sans; pixelSize: 14; weight: Font.Medium }
    }
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: group.compact ? 44 : 48
        color: Style.inset
        radius: 11
        border.color: Style.border
        RowLayout {
            anchors.fill: parent
            anchors.margins: 4
            spacing: 2
            Repeater {
                model: 2
                delegate: Button {
                    id: option
                    required property int index
                    readonly property bool selected: (index === 1) === group.secondActive
                    objectName: group.objectName + index
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    text: index === 0 ? group.first : group.second
                    Accessible.name: group.title + " · " + text
                    Accessible.checkable: true
                    Accessible.checked: selected
                    font {
                        family: Style.sans
                        pixelSize: group.width < 250 ? 13 : 14
                        weight: selected ? Font.DemiBold : Font.Medium
                    }
                    spacing: 7
                    padding: 0
                    display: group.width < 222 ? AbstractButton.TextOnly : AbstractButton.TextBesideIcon
                    icon.source: index === 0 ? group.firstIcon : group.secondIcon
                    icon.width: 18
                    icon.height: 18
                    icon.color: selected ? Style.accentText : Style.muted
                    palette.buttonText: selected ? Style.accentText : (hovered ? Style.text : Style.soft)
                    background: Rectangle {
                        radius: 8
                        border.color: option.visualFocus ? Style.accent : (option.selected ? Style.selectedBorder : "transparent")
                        color: option.selected ? Style.selected : (option.hovered ? Style.hover : "transparent")
                        Behavior on color { ColorAnimation { duration: 100 } }
                    }
                    onClicked: group.chosen(index === 1)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }
}
