import QtQuick
import org.kde.layershell as Shell
import PulseClick

Mini {
    layered: true
    Shell.Window.scope: "pulseclick-mini"
    Shell.Window.layer: Shell.Window.LayerOverlay
    Shell.Window.anchors: Shell.Window.AnchorTop | Shell.Window.AnchorRight
    Shell.Window.margins: backend.miniMargins
    // A new margin needs a surface commit even if the status text is unchanged.
    Shell.Window.onMarginsChanged: update()
    Shell.Window.exclusionZone: -1
    Shell.Window.activateOnShow: false
    Shell.Window.keyboardInteractivity: Shell.Window.KeyboardInteractivityNone
}
