import QtQuick
import QtQuick.Layouts

import PulseClick
Rectangle {
    id: hero
    required property ButtonChannel backend
    required property bool condensed
    readonly property bool live: backend.live
    readonly property bool boost: backend.multiply
    readonly property int rate: live ? (boost ? backend.physical : backend.generated)
                                     : (boost ? backend.threshold : backend.cps)
    readonly property bool narrow: width < 510
    readonly property real previewScale: Math.max(1, Math.min(1.5, width / implicitWidth, height / implicitHeight))
    readonly property int extraSpacing: Math.round(10 * (previewScale - 1))
    readonly property int labelSize: 14 + Math.round(4 * (previewScale - 1))
    readonly property int padding: condensed ? 16 : narrow ? 20 : 27 + extraSpacing

    implicitWidth: 620
    implicitHeight: 156
    radius: condensed ? 12 : 18
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: Style.mix(Style.surface, Style.accent, 0.04) }
        GradientStop { position: 0.57; color: Style.mix(Style.bg, Style.accent, 0.09) }
        GradientStop { position: 1.0; color: Style.mix(Style.surface, Style.accent, 0.16) }
    }
    border.color: Style.mix(Style.surface, Style.accent, 0.28)

    GridLayout {
        id: readout
        anchors.left: parent.left
        anchors.leftMargin: hero.padding
        anchors.verticalCenter: parent.verticalCenter
        width: hero.condensed ? hero.width - 2 * hero.padding : implicitWidth
        columns: hero.condensed ? 3 : 1
        rowSpacing: 2 + hero.extraSpacing
        columnSpacing: 10
        Text {
            readonly property string side: hero.backend.right ? "右键" : "左键"
            Layout.fillWidth: hero.condensed && !detail.visible
            font { family: Style.sans; pixelSize: hero.labelSize; weight: Font.Medium }
            color: Style.soft
            text: hero.condensed && hero.narrow && detail.visible ? side : side + "  ·  "
                + (hero.live ? (hero.boost ? "实测手速" : "实时连点频率")
                             : (hero.boost ? "触发阈值" : "目标频率"))
        }
        Row {
            spacing: hero.condensed ? 5 : 10
            Text {
                id: number
                objectName: "readout"
                font {
                    family: Style.latin
                    pixelSize: hero.condensed ? 24 : hero.narrow ? 49 : Math.round(57 * hero.previewScale)
                    weight: Font.DemiBold
                    letterSpacing: hero.condensed ? -0.5 : -2
                }
                color: Style.text
                text: String(hero.rate)
            }
            Text {
                anchors.baseline: number.baseline
                text: "CPS"
                color: Style.accentText
                font { family: Style.latin; pixelSize: hero.condensed ? 14 : Math.round(20 * hero.previewScale); weight: Font.Medium }
            }
        }
        Text {
            id: detail
            visible: text.length > 0
            Layout.fillWidth: true
            horizontalAlignment: hero.condensed ? Text.AlignRight : Text.AlignLeft
            elide: Text.ElideRight
            color: Style.soft
            font { family: Style.sans; pixelSize: hero.labelSize - 1 }
            text: {
                if (hero.live) {
                    if (hero.boost)
                        return "补点 " + hero.backend.generated + " CPS   ·   累计 " + hero.backend.total + " 次"
                    return "累计连点 " + hero.backend.total + " 次"
                }
                if (hero.boost)
                    return hero.backend.limitEnabled ? "合计上限 " + hero.backend.limit + " CPS" : ""
                const ms = 1000 / hero.backend.cps
                const p = hero.backend.jitter * 0.01
                if (p > 0)
                    return "间隔 " + (ms * (1 - p)).toFixed(1) + " – " + (ms * (1 + p)).toFixed(1) + " ms"
                return "点击间隔 " + ms.toFixed(1) + " ms"
            }
        }
    }

    // A schematic rhythm preview, not a trace of historical data.
    Canvas {
        id: scope
        objectName: "rhythmCanvas"
        visible: !hero.condensed
        anchors.right: parent.right
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(128, hero.width - Math.max(readout.width + hero.padding + 8, hero.width * 0.31))
        height: parent.height - 8
        antialiasing: true
        property real count: hero.rate
        property bool rightButton: hero.backend.right
        property real jitter: hero.backend.jitter / 100
        property bool active: hero.live
        onCountChanged: requestPaint()
        onRightButtonChanged: requestPaint()
        onJitterChanged: requestPaint()
        onActiveChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Connections {
            target: Style.system
            function onPaletteChanged() { scope.requestPaint() }
        }

        onPaint: {
            const g = getContext("2d")
            g.reset()
            const accent = Style.accent
            const line = Style.accentText
            const shell = Style.mix(Style.inset, accent, 0.20)
            const outline = Style.mix(shell, Style.text, 0.48)
            const scale = hero.previewScale
            g.scale(scale, scale)
            const w = width / scale
            const h = height / scale
            const mid = Math.round(h / 2)
            const mx = w - (hero.narrow ? 63 : 86)
            const size = hero.narrow ? 0.86 : 1.0
            g.save()
            const rows = Math.max(1, Math.floor((mid - 6) / 14))
            for (let x = w - 15; x > 0; x -= 14) {
                g.fillStyle = Style.alpha(line, 0.22 * Math.min(1, x / 100))
                for (let y = mid - rows * 14; y <= mid + rows * 14; y += 14)
                    g.fillRect(x, y, 1.4, 1.4)
            }
            const light = g.createRadialGradient(mx, mid, 12, mx, mid, 112)
            light.addColorStop(0, Style.alpha(accent, 0.15))
            light.addColorStop(1, Style.alpha(accent, 0))
            g.fillStyle = light
            g.fillRect(0, 0, w, h)

            const waveEnd = mx - 30 * size
            const pulses = count === 0 ? 0 : Math.max(1, Math.round(waveEnd / Math.max(14, 97 - Math.sqrt(count) * 10.5)))
            const wave = g.createLinearGradient(0, 0, waveEnd, 0)
            wave.addColorStop(0, Style.alpha(line, 0))
            wave.addColorStop(0.35, Style.alpha(line, 0.80))
            wave.addColorStop(1, line)
            g.lineCap = "round"
            g.lineJoin = "round"
            g.beginPath()
            g.moveTo(0, mid)
            for (let i = 0; i < pulses; i++) {
                const step = waveEnd / pulses
                const x = step * (i + 0.5 + Math.sin(i * 8.7 + 3.2) * jitter * 0.55)
                const d = Math.min(1, step / 62)
                g.lineTo(x - 19*d, mid)
                g.lineTo(x - 13*d, mid - 7)
                g.lineTo(x - 7*d, mid + 10)
                g.lineTo(x, mid - 31)
                g.lineTo(x + 7*d, mid + 22)
                g.lineTo(x + 13*d, mid - 6)
                g.lineTo(x + 19*d, mid)
            }
            g.lineTo(waveEnd, mid)
            g.moveTo(mx + 30 * size, mid)
            g.lineTo(w - 1, mid)
            g.strokeStyle = wave
            g.globalAlpha = 0.075
            g.lineWidth = 7
            g.stroke()
            g.globalAlpha = 1
            g.lineWidth = 1.8
            g.stroke()
            g.restore()

            g.save()
            g.translate(mx, mid)
            g.scale(size, size)
            // Draw the two button shells separately around the scroll wheel.
            const body = g.createLinearGradient(-37, -39, 34, 45)
            body.addColorStop(0, shell)
            body.addColorStop(0.56, Style.mix(Style.inset, accent, 0.12))
            body.addColorStop(1, Style.inset)
            g.lineWidth = 1.6
            g.strokeStyle = outline
            g.fillStyle = body
            g.beginPath()
            g.moveTo(0, -49)
            g.bezierCurveTo(25, -49, 35, -33, 36, 0)
            g.bezierCurveTo(37, 33, 27, 50, 0, 50)
            g.bezierCurveTo(-27, 50, -37, 33, -36, 0)
            g.bezierCurveTo(-35, -33, -25, -49, 0, -49)
            g.closePath()
            g.fill()
            g.stroke()
            for (let side = 0; side < 2; ++side) {
                g.save()
                if (side === 1)
                    g.scale(-1, 1)
                const lit = (side === 1) === rightButton
                const key = g.createLinearGradient(0, -47, -24, -6)
                key.addColorStop(0, lit ? Style.mix(accent, Style.ink, 0.20) : Style.mix(shell, Style.text, 0.14))
                key.addColorStop(1, lit ? accent : shell)
                g.fillStyle = key
                g.strokeStyle = lit ? line : outline
                g.lineWidth = 1
                g.beginPath()
                g.moveTo(-2, -46)
                g.bezierCurveTo(-22, -46, -31, -32, -32.5, -6)
                g.quadraticCurveTo(-17, -3, -2, -6)
                g.closePath()
                g.fill()
                g.stroke()
                g.restore()
            }
            g.fillStyle = Style.text
            g.beginPath()
            g.roundedRect(-6.5, -36, 13, 23, 6, 6)
            g.fill()
            g.fillStyle = shell
            g.beginPath()
            g.roundedRect(-3.3, -33, 6.6, 16.5, 3, 3)
            g.fill()
            g.strokeStyle = outline
            g.lineWidth = 1
            for (let j = 0; j < 4; ++j) {
                g.beginPath()
                g.moveTo(-3, -29.5 + j * 3)
                g.lineTo(3, -29.5 + j * 3)
                g.stroke()
            }
            g.strokeStyle = line
            g.lineWidth = 1.6
            g.lineJoin = "round"
            g.beginPath()
            g.moveTo(-9, 24)
            g.lineTo(-4, 24)
            g.lineTo(-1.5, 17)
            g.lineTo(2, 30)
            g.lineTo(4, 23)
            g.lineTo(9, 23)
            g.stroke()
            g.restore()
        }
    }
}
