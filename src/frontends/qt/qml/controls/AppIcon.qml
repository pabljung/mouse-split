import QtQuick
import QtQuick.Shapes

Item {
    id: root
    property string glyph: "mouse"
    property color ink: "#667083"
    implicitWidth: 20
    implicitHeight: 20
    Accessible.ignored: true

    Shape {
        width: 24
        height: 24
        anchors.centerIn: parent
        transformOrigin: Item.Center
        scale: Math.min(root.width, root.height) / 24
        ShapePath {
            strokeColor: root.ink
            strokeWidth: 1.8
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: {
                    switch (root.glyph) {
                    case "mouse": return "M12 2a6 6 0 0 1 6 6v8a6 6 0 0 1-12 0V8a6 6 0 0 1 6-6zM6 10h12M12 2v8"
                    case "monitor": return "M4 3h16a2 2 0 0 1 2 2v11a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2zM12 18v3M8 21h8"
                    case "settings": return "M12 4a8 8 0 1 1 0 16 8 8 0 1 1 0-16zM12 9a3 3 0 1 1 0 6 3 3 0 1 1 0-6zM12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.3 1.3m11.4 11.4L19 19m0-14-1.3 1.3M6.3 17.7 5 19"
                    case "activity": return "M2 12h5l2.5-6 4 12 2.5-6h6"
                    case "connected": return "M12 3a9 9 0 1 1 0 18 9 9 0 1 1 0-18zM8 12l3 3 5-6"
                    case "disconnected": return "M12 3a9 9 0 1 1 0 18 9 9 0 1 1 0-18zM7 17 17 7"
                    case "play": return "M8 4l11 8-11 8z"
                    case "pause": return "M6 5h4v14H6zm8 0h4v14h-4z"
                    case "paint": return "M12 2.5a9.5 9.5 0 1 0 0 19h2a2.2 2.2 0 0 0 1.6-3.8 2 2 0 0 1 1.5-3.4H19a2.5 2.5 0 0 0 2.5-3.4A9.5 9.5 0 0 0 12 2.5zM7 11h.01M10 7h.01M15 7h.01M18 11h.01"
                    case "save": return "M4 2.5h13l3 3v16H4zM7.5 2.5v6h8v-6M7.5 21.5v-8h9v8"
                    case "reset": return "M3.5 11a8.5 8.5 0 1 1 1.3 6M3.5 4v7h7"
                    case "info": return "M12 3a9 9 0 1 1 0 18 9 9 0 1 1 0-18zM12 11v5M12 8h.01"
                    case "check": return "M4.5 12.5 9.5 17.5 19.5 6.5"
                    case "warning": return "M10.1 3.8a2.2 2.2 0 0 1 3.8 0l8 14.2a2.2 2.2 0 0 1-1.9 3.3H4a2.2 2.2 0 0 1-1.9-3.3zM12 9v5M12 17.5h.01"
                    case "error": return "M12 3a9 9 0 1 1 0 18 9 9 0 1 1 0-18zm-3.5 5.5 7 7m0-7-7 7"
                    case "chevron-down": return "M5 9l7 7 7-7"
                    case "close": return "M5 5l14 14M19 5 5 19"
                    default: return ""
                    }
                }
            }
        }
    }
}
