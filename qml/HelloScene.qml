import QtQuick

// A small screen that plays what a shortcut does, again and again.
Rectangle {
    id: scene

    property string act // "launcher", "terminal", "focus", "close", "spaces" or "sheet"
    property bool on: false // the second half of the movement
    readonly property bool two: act === "focus" || act === "spaces" || (act === "terminal" ? on : act === "close" ? !on : false)
    readonly property real gap: width * 0.025

    onActChanged: { on = false; beat.restart(); }
    Timer { id: beat; interval: 1600; repeat: true; running: scene.visible && scene.Window.active; onTriggered: scene.on = !scene.on }

    implicitWidth: 460
    implicitHeight: Math.round(width * 0.58)
    radius: 16
    clip: true
    color: theme.colors.sidebar
    border.width: 1
    border.color: theme.colors.border

    component Glide: NumberAnimation { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } }
    component Frame: Rectangle {
        id: frame
        property bool focused: false
        property string symbol
        radius: 9
        color: theme.colors.surface
        border.width: focused ? 2 : 1
        border.color: focused ? theme.colors.accent : theme.colors.border
        Behavior on x { Glide { } }
        Behavior on width { Glide { } }
        Behavior on scale { Glide { } }
        Behavior on opacity { NumberAnimation { duration: Motion.normal } }
        Behavior on border.color { ColorAnimation { duration: Motion.quick } }
        Icon { anchors.centerIn: parent; width: 34; height: 34; name: frame.symbol; color: frame.focused ? theme.colors.accent : theme.colors.textMuted }
    }

    Rectangle {
        id: strip
        x: scene.gap
        y: scene.gap
        width: parent.width - 2 * scene.gap
        height: 12
        radius: 6
        color: theme.colors.surfaceAlt
        Row {
            anchors.centerIn: parent
            spacing: 5
            Repeater {
                model: 2
                Rectangle { required property int index; readonly property bool here: index === (scene.act === "spaces" && scene.on ? 1 : 0); width: here ? 16 : 6; height: 6; radius: 3; color: here ? theme.colors.accent : theme.colors.textMuted; Behavior on width { Glide { } } }
            }
        }
    }

    Item {
        id: desk
        readonly property real half: (width - scene.gap) / 2
        anchors { left: parent.left; right: parent.right; top: strip.bottom; bottom: parent.bottom; margins: scene.gap }
        clip: true
        Column {
            y: scene.act === "spaces" && scene.on ? -desk.height - spacing : 0
            Behavior on y { Glide { } }
            width: parent.width
            spacing: scene.gap
            Item {
                width: desk.width
                height: desk.height
                Frame { height: parent.height; width: scene.two ? desk.half : desk.width; symbol: "home"; focused: !second.focused }
                Frame { id: second; x: desk.half + scene.gap; height: parent.height; width: desk.half; symbol: "terminal"; opacity: scene.two ? 1 : 0; scale: scene.two ? 1 : 0.8; focused: scene.act === "focus" ? scene.on : scene.act !== "spaces" && scene.two }
            }
            Frame { width: desk.width; height: desk.height; symbol: "browser"; focused: true; opacity: scene.act === "spaces" ? 1 : 0 }
        }
    }

    // The launcher, or the list of the shortcuts.
    Rectangle {
        readonly property bool wide: scene.act === "sheet"
        readonly property bool shown: scene.on && (wide || scene.act === "launcher")
        anchors.centerIn: parent
        width: scene.width * (wide ? 0.72 : 0.46)
        height: scene.height * 0.62
        radius: 12
        color: theme.colors.surfaceAlt
        border.width: 2
        border.color: theme.colors.accent
        opacity: shown ? 1 : 0
        scale: shown ? 1 : 0.9
        Behavior on opacity { NumberAnimation { duration: Motion.quick } }
        Behavior on scale { Glide { } }
        Column {
            id: lines
            visible: parent.opacity > 0
            anchors { fill: parent; margins: 14 }
            spacing: 9
            Repeater {
                model: 5
                Row {
                    required property int index
                    spacing: 8
                    Rectangle { width: parent.parent?.parent.wide ? 44 : 14; height: 14; radius: 4; color: parent.index === 0 ? theme.colors.accent : theme.colors.border }
                    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: lines.width * [0.6, 0.42, 0.52, 0.36, 0.48][parent.index]; height: 7; radius: 4; color: theme.colors.border }
                }
            }
        }
    }
}
