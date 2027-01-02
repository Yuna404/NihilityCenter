import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: root

    property var app: ({})
    signal opened(string key)

    // The web is only asked for a card that stays on screen, not at each letter of a search.
    property bool settled: false
    onAppChanged: { settled = false; wait.restart(); }
    Timer { id: wait; interval: 500; running: true; onTriggered: root.settled = true }
    readonly property string found: { pictures.revision; store.revision; return !app.icon && app.attribute ? pictures.application("nix:" + app.attribute, app.packageName ?? "", settled) : ""; }

    implicitWidth: 292
    implicitHeight: 104
    onClicked: opened(app.key)
    scale: pressed ? 0.985 : 1
    Behavior on scale { ScaleAnimator { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    Accessible.name: app.name ?? ""
    Hint { shown: root.hovered && about.truncated; delay: 900; text: about.text }

    background: Rectangle {
        radius: 14
        color: root.hovered ? theme.cardHover : theme.card
        border.width: root.visualFocus ? 2 : 1
        border.color: root.visualFocus || root.hovered ? theme.colors.accent : theme.colors.border
        Behavior on color { ColorAnimation { duration: Motion.quick } }
        Behavior on border.color { ColorAnimation { duration: Motion.quick } }
        Ripple { control: root; radius: parent.radius }
    }

    contentItem: Item {
        AppIcon {
            id: icon
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            width: 56
            height: 56
            source: root.app.icon || root.found
            kind: root.app.kind ?? "package"
        }
        Column {
            anchors { left: icon.right; right: parent.right; leftMargin: 14; rightMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 4
            Text {
                width: parent.width
                text: root.app.name ?? ""
                color: theme.colors.text
                font.pixelSize: 15
                font.weight: Font.Medium
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            Text {
                id: about
                width: parent.width
                text: root.app.summary ?? ""
                color: theme.colors.textMuted
                font.pixelSize: 12
                maximumLineCount: badges.sources ? 1 : 2
                wrapMode: Text.WordWrap
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            StatusBadges { id: badges; width: parent.width; app: root.app; topPadding: 2 }
        }
    }
}
