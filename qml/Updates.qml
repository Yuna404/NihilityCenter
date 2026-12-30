import QtQuick
import QtQuick.Controls.Basic

// The versions of NihilityOS: how far the update is, what it brings, and what Nix says meanwhile.
Flickable {
    id: root

    signal saveAsked(var action)

    readonly property bool mine: store.task === "update" || store.task === "goback"
    readonly property string step: mine ? store.state : "idle"
    readonly property bool working: ["building", "activating", "password", "cancelling"].includes(step)
    readonly property bool over: ["done", "reboot", "failed"].includes(step)
    readonly property int percent: store.progress.percent ?? -1
    // The changes that wait would be mixed with the update.
    readonly property bool free: store.configured && store.state === "idle" && store.pendingCount === 0
    readonly property bool wide: width >= 720
    readonly property real gap: 18

    function day(seconds) {
        return new Date(seconds * 1000).toLocaleString(Qt.locale(), Tr.french ? "d MMMM yyyy" : "MMMM d, yyyy");
    }
    function amount(size) {
        return Tr.french ? size.replace("iB", "io").replace(".", ",") : size;
    }
    function press() {
        if (step === "building")
            store.cancel();
        else if (over)
            close();
        else if (updates.state === "ready" && updates.fresh)
            saveAsked(() => store.updateSystem());
        else
            updates.check();
    }
    // The update can come with another Nihility Center: it starts again to be that one.
    function close() {
        const renewed = step === "done";
        store.acknowledge();
        if (!renewed || !app.renew())
            updates.check();
    }

    clip: true
    contentHeight: wide ? Math.max(height, 560) : 1320
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    Component.onCompleted: if (!mine) updates.check()
    // The result was read: the other pages work again.
    Component.onDestruction: if (over) store.acknowledge()

    component Card: Rectangle {
        id: card
        default property alias inside: box.data
        property string title
        radius: 16
        color: theme.colors.surface
        border.width: 1
        border.color: theme.colors.border
        Text { id: name; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 18 } text: card.title; color: theme.colors.text; font.pixelSize: 17; font.weight: Font.Bold; elide: Text.ElideRight }
        Item { id: box; anchors { left: parent.left; right: parent.right; top: name.bottom; bottom: parent.bottom; margins: 18; topMargin: 12 } }
    }

    Item {
        id: left
        width: root.wide ? Math.round((root.width - 12 - root.gap) * 0.42) : root.width - 12
        height: root.wide ? root.contentHeight - 4 : 600

        Column {
            id: heading
            width: parent.width
            spacing: 4
            Text { width: parent.width; text: Tr.t("updates"); color: theme.colors.text; font.pixelSize: 26; font.weight: Font.Bold; elide: Text.ElideRight }
            Text { width: parent.width; text: updates.installed > 0 ? Tr.t("updVersion").arg(root.day(updates.installed)) : "NihilityOS"; color: theme.quiet; font.pixelSize: 14; elide: Text.ElideRight }
        }

        // Centered in what is left above the reserved place.
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: heading.height + Math.max(12, (future.y - heading.height - height) / 2)
            width: Math.min(parent.width - 12, 340)
            spacing: 18

            Gauge {
                width: parent.width
                height: implicitHeight
                searching: root.step === "idle" ? updates.state === "checking" || updates.state === "idle" : (root.step === "building" && root.percent < 0) || root.step === "cancelling"
                value: root.step === "building" ? Math.max(0, root.percent) / 100 : ["activating", "password", "done", "reboot"].includes(root.step) ? 1 : root.step === "idle" && updates.state === "ready" && !updates.fresh ? 1 : 0
                tone: root.step === "failed" ? theme.colors.danger : theme.colors.accent
                title: root.step === "building" ? (root.percent < 0 ? Tr.t("updPreparing") : root.percent + " %")
                    : root.step === "failed" ? Tr.t("failed")
                    : root.step === "done" ? Tr.t("done")
                    : root.step === "reboot" ? Tr.t("reboot")
                    : root.step === "cancelling" ? Tr.t("cancelling")
                    : root.working ? Tr.t("activating")
                    : updates.state === "failed" ? Tr.t("updUnknown")
                    : updates.state !== "ready" ? Tr.t("updSearching")
                    : Tr.t(updates.fresh ? "updFresh" : "updCurrent")
                text: {
                    const now = store.progress;
                    if (root.step === "building" && root.percent >= 0)
                        return [now.copies ? Tr.t("updCopied").arg(now.copied).arg(now.copies) + (now.download ? " (" + root.amount(now.download) + ")" : "") : "", now.builds ? Tr.t("updBuilt").arg(now.built).arg(now.builds) : ""].filter(part => part).join("\n");
                    return updates.state === "ready" && root.step === "idle" && updates.fresh ? root.day(updates.newest) : "";
                }
            }
            PushButton {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width, 260)
                implicitHeight: 46
                font.pixelSize: 15
                kind: root.step === "idle" && updates.state === "ready" && updates.fresh || root.over ? "primary" : "soft"
                enabled: root.step === "building" || root.over || (root.step === "idle" && updates.state !== "checking" && (!updates.fresh || root.free))
                text: Tr.t(root.step === "building" ? "cancel" : root.over ? "close" : root.working ? "activating" : updates.state === "ready" && updates.fresh ? "updStart" : "updCheck")
                onClicked: root.press()
            }
            Text {
                width: parent.width
                // Two lines at least: the gauge does not move at each step.
                height: Math.max(36, implicitHeight)
                horizontalAlignment: Text.AlignHCenter
                text: root.step === "failed" ? Tr.pick("system-", "problem-" + store.problem)
                    : root.step === "building" ? Tr.t("buildingText")
                    : root.step === "activating" ? Tr.t("activatingText")
                    : root.step === "reboot" ? Tr.t("rebootText")
                    : root.step === "done" ? Tr.t(store.task === "goback" ? "updBackDone" : "updDone")
                    : root.working ? ""
                    : updates.state === "failed" ? Tr.t("updOffline")
                    : store.pendingCount > 0 ? Tr.t("updPending")
                    : updates.state === "ready" ? Tr.t(updates.fresh ? "updFreshText" : "updCurrentText") : ""
                color: root.step === "failed" ? theme.colors.danger : theme.quiet
                font.pixelSize: 13
                lineHeight: 1.15
                wrapMode: Text.WordWrap
            }
            PushButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.step === "idle" && store.canGoBack
                enabled: root.free
                implicitHeight: 32
                font.pixelSize: 13
                kind: "soft"
                text: Tr.t("updBack")
                onClicked: root.saveAsked(() => store.goBack())
            }
        }

        // Nothing here yet: the place is kept for something that comes later.
        Rectangle {
            id: future
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Math.max(110, Math.round(parent.height * 0.21))
            radius: 16
            color: "transparent"
            border.width: 1
            border.color: theme.colors.border
            Text { anchors.centerIn: parent; text: Tr.t("updFuture"); color: theme.quiet; opacity: 0.6; font.pixelSize: 14; font.weight: Font.DemiBold }
        }
    }

    // ---- Changelog ---- //
    Card {
        id: news
        title: Tr.t("updNews")
        x: root.wide ? left.width + root.gap : 0
        y: root.wide ? 0 : left.height + root.gap
        width: root.wide ? root.width - 12 - x : left.width
        height: root.wide ? Math.round((left.height - root.gap) * 0.47) : 340

        Text { visible: updates.changelog.length === 0; width: parent.width; text: Tr.t(updates.state === "ready" ? "updNoNews" : updates.state === "failed" ? "updUnknown" : "updSearching"); color: theme.quiet; font.pixelSize: 13; wrapMode: Text.WordWrap }
        ListView {
            anchors.fill: parent
            clip: true
            spacing: 18
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            model: updates.changelog
            delegate: Column {
                id: version
                required property var modelData
                width: ListView.view.width - 14
                spacing: 6
                Item {
                    width: parent.width
                    height: Math.max(title.implicitHeight, badge.height)
                    Text { id: title; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, parent.width - (badge.visible ? badge.width + 10 : 0)); text: version.modelData.title; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
                    Badge { id: badge; visible: version.modelData.fresh; anchors { left: title.right; leftMargin: 10; verticalCenter: parent.verticalCenter } text: Tr.t("updNew"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
                }
                Repeater {
                    model: version.modelData.lines
                    Item {
                        required property var modelData
                        width: version.width
                        height: said.implicitHeight
                        Text { visible: parent.modelData.point; x: 2; text: "•"; color: theme.colors.accent; font.pixelSize: 14 }
                        Text { id: said; x: parent.modelData.point ? 16 : 0; width: parent.width - x; text: parent.modelData.text; color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }
                }
            }
        }
    }

    // ---- Console ---- //
    Card {
        id: terminal
        title: Tr.t("updConsole")
        color: theme.colors.sidebar
        x: news.x
        y: news.y + news.height + root.gap
        width: news.width
        height: root.wide ? left.height - y : 330

        // Nix can write hundreds of lines at once: they are shown together, and only the last ones.
        Timer { id: settle; interval: 120; onTriggered: terminal.show() }
        function show() {
            const low = screen.atYEnd;
            output.text = root.mine ? store.log.slice(-20000) : "";
            if (low)
                Qt.callLater(() => screen.contentY = Math.max(0, screen.contentHeight - screen.height));
        }
        Component.onCompleted: show()
        Connections { target: store; function onLogChanged() { if (!settle.running) settle.start(); } }

        Text { visible: output.text === ""; width: parent.width; text: Tr.t("updConsoleEmpty"); color: theme.quiet; font.pixelSize: 13; wrapMode: Text.WordWrap }
        Flickable {
            id: screen
            anchors.fill: parent
            clip: true
            contentHeight: output.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            TextEdit { id: output; width: screen.width - 12; readOnly: true; selectByMouse: true; color: theme.colors.textMuted; selectionColor: theme.colors.accent; selectedTextColor: theme.colors.onAccent; font.family: "monospace"; font.pixelSize: 12; wrapMode: Text.WrapAnywhere; textFormat: TextEdit.PlainText }
        }
    }
}
