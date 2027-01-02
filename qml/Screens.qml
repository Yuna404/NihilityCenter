import QtQuick
import QtQuick.Controls.Basic

// The monitors of Niri or Umbriel: their place, their picture, and a try that goes back by itself.
Item {
    id: root

    property string chosen: ""
    readonly property var items: screens.items
    readonly property var current: items.find(item => item.name === chosen) ?? items[0] ?? null
    readonly property int lit: items.filter(item => item.enabled).length
    readonly property bool free: screens.state === "idle"
    readonly property bool asking: screens.dirty || !free

    Component.onCompleted: { screens.refresh(); compositor.refresh(); }
    // A monitor can be plugged while the page is open.
    Timer { interval: 3000; repeat: true; running: root.visible && root.free; onTriggered: screens.refresh() }

    function speed(value) { return Number(value / 1000).toLocaleString(Qt.locale(Tr.french ? "fr_FR" : "en_US"), "f", value % 1000 < 5 || value % 1000 > 995 ? 0 : 2) + " Hz"; }
    function zooms(now) {
        const usual = [0.5, 0.6, 0.7, 0.75, 0.8, 0.9, 1, 1.25, 1.5, 1.75, 2, 2.25, 2.5, 3];
        return usual.some(value => Math.abs(value - now) < 0.005) ? usual : usual.concat([now]).sort((one, other) => one - other);
    }

    Flickable {
        id: page
        anchors { fill: parent; bottomMargin: bar.height }
        clip: true
        contentHeight: content.implicitHeight + 24
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        Column {
            id: content
            width: Math.min(page.width - 12, 1200)
            x: (page.width - 12 - width) / 2
            spacing: 18

            Column {
                width: parent.width
                spacing: 6
                Text { text: Tr.t("screens"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
                Text { width: parent.width; text: Tr.t(root.items.length === 1 ? "scrText" : "scrTextMany").arg(screens.compositor); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            }

            Rectangle {
                onVisibleChanged: if (visible) page.contentY = 0
                visible: screens.problem !== ""
                width: parent.width
                height: trouble.implicitHeight + 24
                radius: 12
                color: theme.colors.warningSoft
                Text { id: trouble; anchors { left: parent.left; right: parent.right; margins: 16; verticalCenter: parent.verticalCenter } text: screens.problem ? Tr.t("scrProblem-" + screens.problem).arg(screens.compositor) : ""; color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
            }

            // ---- Their Places ---- //
            Rectangle {
                id: desk
                visible: root.items.length > 0
                width: parent.width
                height: 230
                radius: 16
                color: theme.card
                border.width: 1
                border.color: theme.colors.border
                clip: true

                readonly property var shown: root.items.filter(item => item.enabled)
                readonly property real wide: Math.max(1, ...shown.map(item => item.x + item.width))
                readonly property real tall: Math.max(1, ...shown.map(item => item.y + item.height))
                readonly property real ratio: Math.min((width - 80) / wide, (height - 56) / tall)

                Repeater {
                    // A number: the drawings stay the same ones, so they can slide.
                    model: root.items.length
                    AbstractButton {
                        id: screen
                        required property int index
                        readonly property var item: root.items[index] ?? {}
                        readonly property bool active: root.current?.name === item.name
                        property point pull: Qt.point(0, 0)

                        visible: item.enabled === true
                        x: (desk.width - desk.wide * desk.ratio) / 2 + (item.x ?? 0) * desk.ratio + pull.x
                        y: (desk.height - desk.tall * desk.ratio) / 2 + (item.y ?? 0) * desk.ratio + pull.y
                        z: drag.active ? 2 : active ? 1 : 0
                        width: (item.width ?? 0) * desk.ratio
                        height: (item.height ?? 0) * desk.ratio
                        Accessible.name: item.title + ", " + item.name
                        onClicked: root.chosen = item.name
                        HoverHandler { cursorShape: root.lit > 1 ? (drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.PointingHandCursor }
                        Behavior on x { enabled: !drag.active; NumberAnimation { duration: Motion.quick; easing.type: Easing.OutCubic } }
                        Behavior on y { enabled: !drag.active; NumberAnimation { duration: Motion.quick; easing.type: Easing.OutCubic } }
                        Behavior on width { NumberAnimation { duration: Motion.quick; easing.type: Easing.OutCubic } }
                        Behavior on height { NumberAnimation { duration: Motion.quick; easing.type: Easing.OutCubic } }

                        DragHandler {
                            id: drag
                            target: null
                            enabled: root.free && root.lit > 1
                            onActiveTranslationChanged: if (active) screen.pull = Qt.point(activeTranslation.x, activeTranslation.y)
                            onActiveChanged: {
                                if (active) {
                                    root.chosen = screen.item.name;
                                    return;
                                }
                                const x = Math.round(screen.item.x + screen.pull.x / desk.ratio);
                                const y = Math.round(screen.item.y + screen.pull.y / desk.ratio);
                                screen.pull = Qt.point(0, 0);
                                screens.move(screen.item.name, x, y);
                            }
                        }
                        // With the keyboard: one screen further in this direction.
                        function push(dx, dy) { if (root.lit > 1) screens.move(item.name, item.x + dx * desk.wide, item.y + dy * desk.tall); }
                        Keys.onLeftPressed: push(-1, 0)
                        Keys.onRightPressed: push(1, 0)
                        Keys.onUpPressed: push(0, -1)
                        Keys.onDownPressed: push(0, 1)

                        background: Rectangle {
                            // A thin line of the desk stays between two screens.
                            anchors { fill: parent; margins: 2 }
                            radius: 9
                            color: screen.active ? Qt.tint(theme.colors.surface, theme.colors.accentSoft) : theme.colors.surfaceAlt
                            border.width: screen.active || screen.visualFocus ? 2 : 1
                            border.color: screen.active ? theme.colors.accent : screen.visualFocus ? theme.colors.text : theme.colors.border
                            Behavior on color { ColorAnimation { duration: Motion.quick } }
                        }
                        contentItem: Item {
                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 20
                                spacing: 3
                                Text { width: parent.width; text: screen.item.title ?? ""; color: screen.active ? theme.colors.accent : theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; textFormat: Text.PlainText }
                                Text { visible: screen.height > 70; width: parent.width; text: screen.item.name ?? ""; color: theme.quiet; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; textFormat: Text.PlainText }
                            }
                        }
                    }
                }
            }

            // The ones that are off have no place: they wait here.
            Flow {
                visible: root.lit < root.items.length
                width: parent.width
                spacing: 8
                Repeater {
                    model: root.items.filter(item => !item.enabled)
                    PushButton { required property var modelData; kind: "soft"; text: Tr.t("scrOff").arg(modelData.title); onClicked: root.chosen = modelData.name }
                }
            }

            // ---- The Chosen One ---- //
            Rectangle {
                id: card
                visible: root.current !== null
                width: parent.width
                height: settings.implicitHeight + 32
                radius: 16
                color: theme.card
                border.width: 1
                border.color: theme.colors.border
                enabled: root.free
                readonly property var item: root.current ?? ({ name: "", title: "", enabled: false, resolutions: [], refreshes: [], transforms: [], vrrs: [], hdrs: [], scale: 1, refresh: 0, inches: 0 })
                function change(key, value) { screens.set(item.name, key, value); }

                Column {
                    id: settings
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16; leftMargin: 20; rightMargin: 20 }

                    Setting {
                        name: card.item.title
                        note: card.item.name + (card.item.inches > 1 ? "  ·  " + Math.round(card.item.inches) + (Tr.french ? " pouces" : " inches") : "")
                        Check {
                            visible: root.items.length > 1
                            // The last one cannot be turned off.
                            enabled: !card.item.enabled || root.lit > 1
                            opacity: enabled ? 1 : 0.45
                            text: Tr.t("scrOn")
                            checked: card.item.enabled
                            nextCheckState: () => checkState
                            onClicked: card.change("enabled", !card.item.enabled)
                        }
                    }
                    Column {
                        visible: card.item.enabled
                        width: parent.width
                        Setting { name: Tr.t("scrResolution"); Choice { Accessible.name: parent.parent.name; values: card.item.resolutions; current: card.item.resolution; onPicked: value => card.change("resolution", value) } }
                        Setting { name: Tr.t("scrRefresh"); Choice { Accessible.name: parent.parent.name; values: card.item.refreshes; current: card.item.refresh; label: value => root.speed(value); onPicked: value => card.change("refresh", value) } }
                        Setting { name: Tr.t("scrScale"); note: Tr.t("scrScaleText"); Choice { Accessible.name: parent.parent.name; values: root.zooms(card.item.scale); current: values.find(value => Math.abs(value - card.item.scale) < 0.005); label: value => Math.round((value ?? 1) * 100) + " %"; onPicked: value => card.change("scale", value) } }
                        Setting { name: Tr.t("scrTurn"); Choice { Accessible.name: parent.parent.name; values: card.item.transforms; current: card.item.transform; label: value => Tr.t("scrTurn-" + value); onPicked: value => card.change("transform", value) } }
                        Setting { visible: card.item.vrrs.length > 0; name: "VRR"; note: Tr.t("scrVrrText"); Choice { Accessible.name: parent.parent.name; values: card.item.vrrs; current: card.item.vrr; label: value => Tr.t("scrVrr-" + value); onPicked: value => card.change("vrr", value) } }
                        Setting { visible: card.item.hdrs.length > 0; name: "HDR"; note: Tr.t("scrHdrText"); Choice { Accessible.name: parent.parent.name; values: card.item.hdrs; current: card.item.hdr; label: value => Tr.t("scrHdr-" + value); onPicked: value => card.change("hdr", value) } }
                    }
                }
            }

            // Used as soon as they are changed, without a try.
            TuneCard {
                id: old
                readonly property var items: (compositor.pages.screens ?? []).filter(item => item.id !== "gameScreen" || root.lit > 1).concat(store.steamSize ? [{ id: "steamSize", group: "oldApps" }] : [])
                visible: root.items.length > 0 && items.length > 0
                title: Tr.t("cmpGroup-oldApps")
                Repeater { model: old.items; TuneLine { } }
                Text { visible: compositor.problem !== ""; width: parent.width; text: compositor.problem ? Tr.t("cmpProblem-" + compositor.problem).arg(compositor.name) : ""; color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
            }
        }
    }

    Message { visible: root.items.length === 0; icon: "screens"; title: screens.problem ? Tr.t("scrProblem-" + screens.problem).arg(screens.compositor) : Tr.t("scrLoading") }

    Item {
        id: bar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: root.asking ? 58 : 0
        visible: height > 0
        clip: true
        Behavior on height { NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } }
        Text { anchors { left: parent.left; right: actions.left; rightMargin: 16; verticalCenter: actions.verticalCenter } text: Tr.t(screens.state === "saving" ? "scrSaving" : screens.state === "applying" ? "scrApplying" : "scrWaiting"); color: theme.quiet; font.pixelSize: 13; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight }
        Row {
            id: actions
            anchors { right: parent.right; rightMargin: 12; bottom: parent.bottom; bottomMargin: 4 }
            spacing: 10
            PushButton { enabled: root.free; kind: "soft"; text: Tr.t("cancel"); onClicked: screens.reset() }
            PushButton { enabled: root.free; text: Tr.t("scrTry"); onClicked: screens.apply() }
        }
    }

    Sheet {
        id: question
        visible: screens.state === "trying"
        width: Math.min(440, parent.width - 60)
        closePolicy: Popup.NoAutoClose
        onOpened: back.forceActiveFocus()
        contentItem: Column {
            spacing: 14
            Keys.onEscapePressed: screens.undo()
            Text { width: parent.width; text: Tr.t("scrKeep"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("scrCountdown").arg(screens.seconds); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Rectangle {
                width: parent.width
                height: 6
                radius: 3
                color: theme.colors.surfaceAlt
                Rectangle { width: parent.width * screens.seconds / 15; height: parent.height; radius: 3; color: theme.colors.accent; Behavior on width { NumberAnimation { duration: 1000 } } }
            }
            Row {
                anchors.right: parent.right
                topPadding: 6
                spacing: 10
                PushButton { id: back; kind: "soft"; text: Tr.t("scrBack"); onClicked: screens.undo() }
                PushButton { text: Tr.t("scrKeepIt"); onClicked: screens.keep() }
            }
        }
    }
}
