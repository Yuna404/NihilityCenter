import QtQuick
import QtQuick.Controls.Basic

// The versions of NihilityOS: how far the update is, what it brings, and what Nix says meanwhile.
Flickable {
    id: root

    signal saveAsked(var action)
    signal backAsked(var entry)
    signal versionsAsked()
    signal limitAsked(int count)

    property var kept: storage.generations()
    Connections { target: store; function onStateChanged() { root.kept = storage.generations(); } }
    // The newest ones. The one that runs is always there, even when it is older.
    function near(most) {
        const list = kept.slice(0, most);
        const used = kept.find(entry => entry.chosen);
        return used && !list.includes(used) ? list.slice(0, most - 1).concat(used) : list;
    }

    readonly property bool mine: store.task === "update" || store.task === "goback"
    readonly property string step: mine ? store.state : "idle"
    readonly property bool stoppable: step === "building" || (step === "activating" && store.asking)
    readonly property bool working: ["building", "activating", "password", "cancelling"].includes(step)
    readonly property bool over: ["done", "reboot", "failed"].includes(step)
    readonly property var cause: step === "failed" ? report.cause() : ({}) // why it failed
    readonly property string units: step === "done" || step === "reboot" ? Tr.unitsIn(store.log) : "" // that did not start
    readonly property int percent: store.progress.percent ?? -1
    // The changes that wait would be mixed with the update.
    readonly property bool free: store.configured && store.state === "idle" && store.pendingCount === 0
    readonly property bool told: output.length > 0 || mine // the console has something to say
    readonly property bool wide: width >= 720
    readonly property real gap: 18
    // The two boxes at the bottom start on the same line, whatever the size of the window.
    readonly property real half: Math.round((left.height - gap) / 2)

    function day(seconds) {
        return new Date(seconds * 1000).toLocaleString(Qt.locale(), Tr.french ? "d MMMM yyyy" : "MMMM d, yyyy");
    }
    function amount(size) {
        return Tr.french ? size.replace("iB", "io").replace(".", ",") : size;
    }
    function press() {
        if (stoppable)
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
    contentHeight: wide ? Math.max(height, 600) : terminal.y + terminal.height + 14
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    Component.onCompleted: if (!mine) updates.check()
    // The result was read: the other pages work again.
    Component.onDestruction: if (over) store.acknowledge()

    component Card: Rectangle {
        id: card
        default property alias inside: box.data
        property string title
        property color ink: theme.colors.text
        radius: 16
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
        Text { id: name; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 18 } text: card.title; color: card.ink; font.pixelSize: 17; font.weight: Font.Bold; elide: Text.ElideRight }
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

        // Centered in what is left above the versions.
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: heading.height + Math.max(8, (root.half - heading.height - height) / 2)
            width: Math.min(parent.width - 12, 340)
            spacing: 14

            Gauge {
                anchors.horizontalCenter: parent.horizontalCenter
                // Smaller when the window is low: the button and its text always have their place.
                width: Math.min(parent.width, Math.max(170, (root.half - heading.height - (root.step === "failed" ? 170 : 130)) / 0.56))
                height: implicitHeight
                searching: root.step === "idle" ? updates.state === "checking" || updates.state === "idle" : (root.step === "building" && root.percent < 0) || root.step === "cancelling"
                value: root.step === "building" ? Math.max(0, root.percent) / 100 : ["activating", "password", "done", "reboot"].includes(root.step) ? 1 : root.step === "idle" && updates.state === "ready" && !updates.fresh ? 1 : 0
                tone: root.step === "failed" ? theme.colors.danger : theme.colors.accent
                title: root.step === "building" ? (root.percent < 0 ? Tr.t("updPreparing") : root.percent + " %")
                    : root.step === "failed" ? Tr.t("updFailed")
                    : root.step === "done" ? Tr.t("done")
                    : root.step === "reboot" ? Tr.t("reboot")
                    : root.step === "cancelling" ? Tr.t("cancelling")
                    : root.working ? Tr.pick(store.task + "-", "activating")
                    : updates.state === "failed" ? Tr.t("updUnknown")
                    : updates.state !== "ready" ? Tr.t("updSearching")
                    : Tr.t(updates.fresh ? "updFresh" : "updCurrent")
                text: {
                    const now = store.progress;
                    if (root.step === "failed")
                        return Tr.t("failed");
                    if (root.step === "building" && root.percent >= 0)
                        return [now.copies ? Tr.t("updCopied").arg(now.copied).arg(now.copies) + (now.download ? " (" + root.amount(now.download) + ")" : "") : "", now.builds ? Tr.t("updBuilt").arg(now.built).arg(now.builds) : ""].filter(part => part).join("\n");
                    return updates.state === "ready" && root.step === "idle" && updates.fresh ? root.day(updates.newest) : "";
                }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 10
                PushButton {
                    width: copier.visible ? 110 : Math.min(left.width - 12, 260)
                    implicitHeight: 46
                    font.pixelSize: 15
                    kind: root.step === "idle" && updates.state === "ready" && updates.fresh || root.over ? "primary" : "soft"
                    enabled: root.stoppable || root.over || (root.step === "idle" && updates.state !== "checking" && (!updates.fresh || root.free))
                    text: Tr.t(root.stoppable ? "cancel" : root.over ? "close" : root.working ? "activating" : updates.state === "ready" && updates.fresh ? "updStart" : "updCheck")
                    onClicked: root.press()
                }
                CopyReport {
                    id: copier
                    visible: root.units !== "" || (root.step === "failed" && !["password", "not-admin", "elsewhere"].includes(store.problem))
                    implicitHeight: 46
                    shown: said.text
                }
            }
            Text {
                id: said
                width: parent.width
                // Two lines at least: the gauge does not move at each step.
                height: Math.max(36, implicitHeight)
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: (root.cause.key ? Tr.trouble(root.cause).title + "\n" + Tr.trouble(root.cause).text
                    : root.step === "failed" ? Tr.pick(store.task === "goback" ? "goback-" : "system-", "problem-" + store.problem)
                    : root.step === "building" ? Tr.t("buildingText")
                    : root.step === "activating" ? Tr.t("activatingText")
                    : root.step === "reboot" ? Tr.t("rebootText")
                    : root.step === "done" ? Tr.t(store.task !== "goback" ? "updDone" : root.kept.find(entry => entry.chosen)?.kept ? "updBackDone" : "updBackOnce")
                    : root.working ? ""
                    : updates.state === "failed" ? Tr.t("updOffline")
                    : store.pendingCount > 0 ? Tr.t("updPending")
                    : updates.state === "ready" ? Tr.t(updates.fresh ? "updFreshText" : "updCurrentText") : "")
                    + (root.units ? "\n" + Tr.t("unitsFailed").arg(root.units) : "")
                color: root.step === "failed" ? theme.colors.danger : theme.quiet
                font.pixelSize: 13
                lineHeight: 1.15
                wrapMode: Text.WordWrap
            }
        }

        // ---- Versions ---- //
        Card {
            id: versions
            // As many as the place allows.
            readonly property int most: Math.max(1, Math.floor((height - 108) / 42))
            // Faces the console, as high as it.
            width: parent.width
            y: root.half + root.gap
            height: parent.height - y
            title: Tr.t("versions")
            Column {
                width: parent.width
                Repeater {
                    model: root.near(versions.most)
                    VersionLine { required property var modelData; width: parent.width; entry: modelData; free: root.free; onAsked: root.backAsked(modelData) }
                }
            }
            VersionLimit { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } enabled: root.free; onPicked: count => root.limitAsked(count) }
            PushButton { parent: versions; anchors { right: parent.right; top: parent.top; margins: 14 } kind: "soft"; implicitHeight: 28; leftPadding: 12; rightPadding: 12; font.pixelSize: 12; text: Tr.t("versionsMore"); Accessible.name: Tr.t("versionsManage"); onClicked: root.versionsAsked() }
        }
    }

    // ---- Changelog ---- //
    Card {
        id: news
        title: Tr.t("updNews")
        x: root.wide ? left.width + root.gap : 0
        y: root.wide ? 0 : left.height + root.gap
        width: root.wide ? root.width - 12 - x : left.width
        // Before the update, the room of the console is for what is new.
        height: !root.wide ? 340 : root.told ? root.half : left.height - 92 - root.gap
        Behavior on height { enabled: news.visible; NumberAnimation { duration: Motion.normal; easing.type: Easing.OutCubic } }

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
                // A big update has a name and its drawing: "Zephyro (january 2027) : the rest".
                readonly property var named: modelData.title.match(/^(Zephyro)\b[^:]*:\s*(.+)$/)
                width: ListView.view.width - 14
                spacing: 6
                Image {
                    id: banner
                    visible: version.named !== null
                    width: Math.min(parent.width, 720)
                    height: width * 340 / 1200
                    source: visible ? "qrc:/qt/qml/NihilityCenter/data/zephyro.svg" : ""
                    sourceSize.width: 1440
                    mipmap: true
                    Column {
                        x: parent.width * 0.06
                        anchors.verticalCenter: parent.verticalCenter
                        Text { text: "NihilityOS"; color: "#d9fbff"; font.pixelSize: Math.max(11, banner.width * 0.024) }
                        Text { text: version.named?.[1] ?? ""; color: "#ffffff"; font.pixelSize: banner.width * 0.075; font.weight: Font.Bold }
                    }
                }
                Item { visible: banner.visible; width: 1; height: 2 }
                Item {
                    width: parent.width
                    height: Math.max(title.implicitHeight, badge.height)
                    Text { id: title; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, parent.width - (badge.visible ? badge.width + 10 : 0)); text: version.named ? version.named[2][0].toUpperCase() + version.named[2].slice(1) : version.modelData.title; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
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
        color: theme.terminal.background
        ink: theme.terminal.foreground
        x: news.x
        y: news.y + news.height + root.gap
        width: news.width
        height: root.wide ? left.height - y : root.told ? 330 : 92

        // Nix can write hundreds of lines at once: they are shown together, and only the last ones.
        Timer { id: settle; interval: 120; onTriggered: terminal.show() }
        function show() {
            const low = screen.atYEnd;
            output.text = root.mine && store.painted ? theme.paint(store.painted) : "";
            if (low)
                Qt.callLater(() => screen.contentY = Math.max(0, screen.contentHeight - screen.height));
        }
        Component.onCompleted: show()
        Connections { target: store; function onLogChanged() { if (!settle.running) settle.start(); } }
        Connections { target: theme; function onChanged() { terminal.show(); } }

        Text { visible: output.length === 0; width: parent.width; text: Tr.t("updConsoleEmpty"); color: Qt.alpha(terminal.ink, 0.75); font.pixelSize: 13; wrapMode: Text.WordWrap }
        Flickable {
            id: screen
            anchors.fill: parent
            clip: true
            contentHeight: output.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            TextEdit { id: output; ContextMenu.onRequested: place => EditMenu.show(output, place); width: screen.width - 12; readOnly: true; selectByMouse: true; color: terminal.ink; selectionColor: theme.colors.accent; selectedTextColor: theme.colors.onAccent; font.family: "monospace"; font.pixelSize: 12; wrapMode: Text.WrapAnywhere; textFormat: TextEdit.RichText }
        }
    }
}
