import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: root

    signal opened(string key)
    signal browse()
    signal serviceAsked(string id)
    // The same columns as the other pages, but never more than the applications of a section.
    readonly property int columns: Math.max(1, Math.min(6, Math.floor(width / 290)))
    property var sections: catalog.count > 0 ? catalog.featured() : []

    component Arrow: AbstractButton {
        id: arrow
        property bool forward: false
        implicitWidth: 28
        implicitHeight: 28
        opacity: enabled ? 1 : 0.35
        Accessible.name: text
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: height / 2
            color: arrow.hovered ? theme.cardHover : theme.card
            border.width: 1
            border.color: arrow.visualFocus ? theme.colors.accent : theme.colors.border
            Ripple { control: arrow; radius: parent.radius }
        }
        contentItem: Item { Icon { anchors.centerIn: parent; width: 14; height: 14; name: "back"; rotation: arrow.forward ? 180 : 0; color: theme.colors.text } }
    }

    clip: true
    contentHeight: content.implicitHeight + 24
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    Column {
        id: content
        width: root.width - 12
        spacing: 26

        Rectangle {
            id: hero
            readonly property bool wide: width > 640
            width: parent.width
            height: Math.max(176, heroTexts.implicitHeight + 44)
            radius: 18
            clip: true
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: theme.hero[0] }
                GradientStop { position: 0.55; color: theme.hero[1] }
                GradientStop { position: 1; color: theme.hero[2] }
            }

            Column {
                id: heroTexts
                anchors { left: parent.left; leftMargin: 30; verticalCenter: parent.verticalCenter }
                width: Math.min(560, parent.width - (hero.wide ? 230 : 60))
                spacing: 8
                Text { width: parent.width; wrapMode: Text.WordWrap; text: Tr.t("heroTitle"); color: "white"; font.pixelSize: 28; font.weight: Font.Bold }
                Text {
                    width: parent.width
                    text: Tr.t("heroText")
                    color: "#e8ffffff"
                    font.pixelSize: 14
                    lineHeight: 1.15
                    wrapMode: Text.WordWrap
                }
                Item { width: 1; height: 2 }
                Button {
                    id: button
                    text: Tr.t("heroButton")
                    leftPadding: 18
                    rightPadding: 18
                    implicitHeight: 36
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    onClicked: root.browse()
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    contentItem: Text { text: button.text; font: button.font; color: "#18202a"; verticalAlignment: Text.AlignVCenter }
                    background: Rectangle { radius: height / 2; color: button.hovered ? "white" : "#eaffffff"; Ripple { control: button; radius: parent.radius; tone: "#18202a" } }
                }
            }
            Item {
                visible: hero.wide
                anchors { right: parent.right; rightMargin: 36; bottom: parent.bottom }
                width: acheron.width
                height: 166
                // She comes up from behind the edge of the banner.
                Image {
                    id: acheron
                    y: 190
                    height: 166
                    source: "data/acheron.png"
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                    SequentialAnimation {
                        running: true
                        PauseAnimation { duration: 200 }
                        YAnimator { target: acheron; from: 190; to: 0; duration: 1500; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } }
                    }
                }
            }
        }

        // ---- Flatpak is not there ---- //
        Rectangle {
            id: advice
            visible: { store.revision; return store.configured && store.flathubProblem !== "" && services.items.some(item => item.id === "flatpak") && store.status("service:flatpak", "") === "" && !theme.hidden.includes("flatpak"); }
            width: parent.width
            height: adviceBox.implicitHeight + 36
            radius: 14
            color: Qt.tint(theme.card, theme.colors.accentSoft)
            border.width: 1
            border.color: theme.colors.border
            Icon { x: 18; y: 18; width: 24; height: 24; name: "package"; color: theme.colors.accent }
            Column {
                id: adviceBox
                anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 58; rightMargin: 18; topMargin: 18 }
                spacing: 6
                Text { width: parent.width; text: Tr.t("flatpakTitle"); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
                Text { width: parent.width; text: Tr.t("flatpakText"); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
                Flow {
                    width: parent.width
                    topPadding: 6
                    spacing: 10
                    PushButton { text: Tr.t("flatpakAdd"); onClicked: root.serviceAsked("flatpak") }
                    PushButton { kind: "soft"; text: Tr.t("flatpakHide"); onClicked: theme.hide("flatpak") }
                }
            }
        }

        Repeater {
            model: root.sections
            Column {
                id: section
                required property var modelData
                width: content.width
                spacing: 12
                Item {
                    width: parent.width
                    height: 28
                    Text { anchors.verticalCenter: parent.verticalCenter; text: Tr.t(section.modelData.title); color: theme.colors.text; font.pixelSize: 19; font.weight: Font.DemiBold }
                    Row {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        spacing: 6
                        visible: list.count > root.columns
                        Arrow { enabled: list.first > 0; text: Tr.t("previous"); onClicked: list.show(list.first - root.columns) }
                        Arrow { forward: true; enabled: list.first < list.last; text: Tr.t("next"); onClicked: list.show(list.first + root.columns) }
                    }
                }
                ListView {
                    id: list
                    // Only whole cards are shown, the arrows bring the other ones.
                    property int first: 0
                    readonly property int last: Math.max(0, count - root.columns)
                    readonly property real step: (width + spacing) / root.columns
                    function show(index) { first = Math.max(0, Math.min(last, index)); }
                    onLastChanged: show(first)
                    interactive: false
                    contentX: first * step
                    cacheBuffer: 4000 // the few other cards are ready for the keyboard
                    Behavior on contentX { NumberAnimation { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
                    width: parent.width
                    height: 104
                    orientation: ListView.Horizontal
                    spacing: 12
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: section.modelData.apps
                    delegate: AppCard {
                        required property var modelData
                        required property int index
                        width: list.step - list.spacing
                        onVisualFocusChanged: if (visualFocus) list.show(Math.max(index - root.columns + 1, Math.min(index, list.first)))
                        app: modelData
                        onOpened: key => root.opened(key)
                    }
                }
            }
        }
    }
}
