import QtQuick
import QtQuick.Shapes

// A half circle that fills from left to right. A small part turns around while there is no number to show.
Item {
    id: root

    property real value: 0 // from 0 to 1
    property bool searching: false
    property color tone: theme.colors.accent
    property string title
    property string text
    readonly property real thickness: Math.max(12, width * 0.055)
    readonly property real radius: (width - thickness) / 2
    property real shown: value
    Behavior on shown { NumberAnimation { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } }
    property real turn: 0
    NumberAnimation on turn { running: root.searching && root.visible; loops: Animation.Infinite; from: 0; to: 1; duration: 2600 }

    implicitHeight: width / 2 + thickness
    Accessible.role: Accessible.ProgressBar
    Accessible.name: title + " " + text

    component Arc: ShapePath {
        id: arc
        property real start: 0
        property real part: 1
        fillColor: "transparent"
        strokeWidth: root.thickness
        capStyle: ShapePath.RoundCap
        PathAngleArc { centerX: root.width / 2; centerY: root.width / 2; radiusX: root.radius; radiusY: root.radius; startAngle: 180 + 180 * arc.start; sweepAngle: 180 * arc.part }
    }
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        Arc { strokeColor: theme.colors.surfaceAlt }
    }
    Shape {
        anchors.fill: parent
        visible: root.searching || root.shown > 0.002
        preferredRendererType: Shape.CurveRenderer
        Arc {
            // It goes to the other end and comes back.
            start: root.searching ? 0.8 * (1 - Math.cos(root.turn * 2 * Math.PI)) / 2 : 0
            part: root.searching ? 0.2 : Math.min(1, root.shown)
            strokeColor: root.tone
            Behavior on strokeColor { ColorAnimation { duration: Motion.normal } }
        }
    }
    Column {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.thickness }
        width: parent.width - 4 * root.thickness
        spacing: 2
        Text { width: parent.width; text: root.title; color: theme.colors.text; horizontalAlignment: Text.AlignHCenter; font.pixelSize: Math.round(root.width * (/^\d/.test(text) ? 0.17 : 0.095)); font.weight: Font.Bold; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; elide: Text.ElideRight }
        Text { width: parent.width; text: root.text; color: theme.quiet; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 13; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight }
    }
}
