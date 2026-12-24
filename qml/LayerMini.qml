import QtQuick
import org.kde.layershell as Shell

LayerPanel {
    id: panel

    // Wayland sends positions relative to the surface that received the press.
    // Keep that surface still for the entire grab and move only the preview.
    Shell.Window.margins: dragging ? dragOrigin : backend.miniMargins
    contentItem.opacity: preview.ready ? 0 : 1

    LayerPanel {
        id: preview
        objectName: "miniDragPreview"
        backend: panel.backend
        transientParent: null
        screen: panel.screen
        flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
        visible: panel.visible && panel.dragging
        // Leave the original visible while the compositor configures this surface.
        property bool ready: false
        onFrameSwapped: ready = visible
        onVisibleChanged: if (!visible) ready = false
    }
}
