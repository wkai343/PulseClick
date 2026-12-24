pragma Singleton
import QtQuick

QtObject {
    readonly property SystemPalette system: SystemPalette { colorGroup: SystemPalette.Active }
    readonly property color bg: system.window
    readonly property color text: system.windowText
    readonly property bool dark: bg.hslLightness < text.hslLightness
    readonly property color surface: Qt.colorEqual(system.alternateBase, bg)
                                     ? mix(bg, text, 0.05) : system.alternateBase
    readonly property color inset: system.base
    readonly property color border: mix(bg, text, 0.17)
    readonly property color hover: mix(surface, text, 0.09)
    readonly property color track: mix(surface, text, 0.22)
    readonly property color disabled: mix(surface, text, 0.40)
    readonly property color soft: mix(bg, text, 0.82)
    readonly property color muted: mix(bg, text, 0.68)
    readonly property color overlay: alpha("black", dark ? 0.60 : 0.32)

    // Qt versions before 6.7 expose only the selection highlight.
    readonly property color accent: system.accent ?? system.highlight
    readonly property color ink: onFill(accent)
    readonly property color selected: mix(inset, accent, dark ? 0.20 : 0.13)
    readonly property color selectedBorder: mix(inset, accent, 0.48)
    readonly property color accentText: readable(accent, selected)

    // QPalette has no warning or destructive-action roles.
    readonly property color warn: dark ? "#ffcd85" : "#845200"
    readonly property color danger: dark ? "#ffb4ab" : "#b3261e"
    readonly property color dangerInk: onFill(danger)
    readonly property color dangerBorder: mix(surface, danger, 0.48)
    readonly property string sans: "Noto Sans CJK SC"
    readonly property string latin: "Inter"

    function alpha(c: color, opacity: real): color {
        return Qt.rgba(c.r, c.g, c.b, opacity)
    }

    function mix(base: color, tint: color, amount: real): color {
        return Qt.tint(base, alpha(tint, amount))
    }

    function buttonFill(destructive: bool, hovered: bool, pressed: bool): color {
        const fill = destructive ? danger : accent
        if (!hovered && !pressed)
            return fill
        const label = destructive ? dangerInk : ink
        return mix(fill, label.hslLightness > 0.5 ? "black" : "white", pressed ? 0.22 : 0.11)
    }

    function subtleFill(destructive: bool, hovered: bool): color {
        return mix(surface, destructive ? danger : accent, hovered ? 0.19 : 0.10)
    }

    function linear(channel: real): real {
        return channel <= 0.04045 ? channel / 12.92 : Math.pow((channel + 0.055) / 1.055, 2.4)
    }

    function luminance(c: color): real {
        return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b)
    }

    function contrast(a: color, b: color): real {
        const x = luminance(a)
        const y = luminance(b)
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
    }

    function onFill(fill: color): color {
        if (contrast(system.highlightedText, fill) >= 4.5)
            return system.highlightedText
        return contrast("white", fill) > contrast("black", fill) ? "white" : "black"
    }

    // Keep the actual accent on fills, but make small labels legible on a tinted surface.
    function readable(tone: color, background: color): color {
        for (let i = 0; i < 10; ++i) {
            const candidate = mix(tone, text, i / 10)
            if (contrast(candidate, background) >= 4.5)
                return candidate
        }
        return text
    }
}
