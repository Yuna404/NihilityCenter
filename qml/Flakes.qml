import QtQuick
import QtQuick.Controls.Basic

// Flakes: a link or a search on GitHub, then the packages that were recognised.
Item {
    id: root

    property string tab: "search"
    property string asked: "" // a link to open at once, or the tab of the installed ones
    onAskedChanged: if (asked === "installed") tab = asked; else if (asked) { field.text = asked; add(); }
    signal applyAsked()
    signal serviceAsked(string id)
    signal flatpakRemoveAsked()
    readonly property bool link: flakes.address(field.text) !== ""

    // "flake:github:owner/project/commit#package". The project keeps "gitlab:" or "codeberg:", not "github:".
    function parts(key) {
        const found = key.match(/^flake:(github|gitlab|codeberg):([^\/]+\/[^\/]+)\/([0-9a-f]+)(\?dir=[^#]+)?#(.+)$/);
        const module = found[5].match(/^(nixosModules|homeModules|homeManagerModules)\.(.+)$/);
        const project = found[1] === "github" ? found[2] : found[1] + ":" + found[2];
        return { project: project, name: found[2].split("/")[1], version: found[3].slice(0, 7), folder: found[4] ?? "", attribute: found[5], module: module !== null, home: module !== null && module[1] !== "nixosModules", label: module ? module[2] : found[5] };
    }
    function source(project) { return project.includes(":") ? project : "github:" + project; }
    function hardware(key) { return store.settings(key).some(setting => setting.path[0] === "udev" && setting.value); }
    // Hardware rules run with full rights: a new version of them is trusted again.
    function needsTrust(key) {
        if (store.status(key, "") !== "" || store.settings(key).length > 0)
            return false;
        const old = other(key, false);
        return old !== "" && hardware(old);
    }
    // The same package in another version, in the list or about to leave it.
    function other(key, leaving) {
        const wanted = parts(key);
        const keys = leaving ? store.pending.filter(change => !change.adding && change.key.startsWith("flake:")).map(change => change.key) : store.flakes;
        return keys.find(other => {
            if (other === key || !other.endsWith("#" + wanted.attribute))
                return false;
            const one = parts(other);
            return one.project.toLowerCase() === wanted.project.toLowerCase() && one.attribute === wanted.attribute && (store.status(other, "") === "removing") === leaving;
        }) ?? "";
    }
    function add() {
        if (link) {
            flakes.read(field.text);
        } else {
            flakes.close();
            tab = "search";
            flakes.search(field.text);
        }
    }

    // An update removes the old version, and its cancellation keeps it.
    function toggle(keys) {
        store.toggleAll([].concat(...keys.map(key => {
            const status = store.status(key, "");
            const old = status === "installed" || status === "removing" ? "" : other(key, status === "adding");
            // The settings follow the new version.
            if (old && status === "" && store.settings(key).length === 0)
                store.useSettings(key, store.settings(old));
            return old ? [old, key] : [key];
        })));
    }
    function called(key) {
        const one = parts(key);
        return store.picture(key).name || (one.label === "default" ? one.name : one.label);
    }
    function remove(key) {
        removal.ask(key, called(key), "", paths => { store.toggle(key); leftovers.plan(key, paths); });
    }
    RemoveApp { id: removal }
    SelectionSheet {
        id: bulk
        flakesOnly: true
        onUpdateAsked: keys => { choosing.stop(); root.check(keys); }
        onRemoveAsked: entries => { choosing.stop(); removal.askAll(entries); }
    }

    // Asks about the binary caches first, when there is a new one.
    function choose(keys) {
        const ask = keys.find(needsTrust);
        if (ask !== undefined) {
            // The others first, then the window of this one.
            const rest = keys.filter(key => !needsTrust(key));
            if (rest.length > 0)
                choose(rest);
            configure(ask);
            return;
        }
        const project = flakes.found.project;
        keys.forEach(key => { if (store.status(key, "") === "") store.useBranch(key, flakes.followed()); });
        const fresh = keys.some(key => store.status(key, "") === "") ? store.newCaches(project, flakes.found.caches) : [];
        const answered = store.pending.some(change => change.adding && change.key.startsWith("flake:" + source(project) + "/"));
        if (fresh.length === 0 || answered)
            toggle(keys);
        else
            cache.ask(keys, project, flakes.found.caches, fresh);
    }

    function configure(key) {
        const one = parts(key);
        const old = other(key, false);
        const saved = store.settings(key);
        const status = store.status(key, "");
        // A module, or hardware rules, are trusted for one version: a new one asks again.
        const known = status === "installed" && (one.module || hardware(key));
        settings.open_(key, one.name + (one.label === "default" ? "" : "  ·  " + one.label), saved.length > 0 || old === "" ? saved : store.settings(old), known, store.services(old || key));
    }
    FlakeSettings {
        id: settings
        onAccepted: (key, wanted) => {
            store.useSettings(key, wanted);
            if (store.status(key, "") === "")
                root.choose([key]);
        }
    }

    // The boxes are the changes that wait: the bar at the bottom counts and applies them.
    property bool selecting: false
    readonly property var available: {
        store.revision;
        return flakes.state === "ready" ? flakes.found.packages.map(one => one.key).filter(key => store.status(key, "") === "") : [];
    }
    Connections { target: flakes; function onChanged() { root.selecting = false; } }

    Component.onDestruction: { flakes.close(); flakes.cancelUpdates(); }

    // ---- All Updates ---- //
    Connections { target: flakes; function onUpdatesReady() { updates.open(); } }
    Sheet {
        id: updates
        readonly property var fresh: flakes.updates.filter(one => one.state === "new")
        readonly property var failed: flakes.updates.filter(one => one.state === "failed")
        // Other changes that wait are not applied without a word.
        property bool later: false
        property var ticked: ({})
        property bool stale: false
        // A module or hardware rules run with full rights: not ticked for the user.
        function risky(one) {
            const old = root.other(one.key, false);
            return old !== "" && (root.parts(one.key).module || root.hardware(old));
        }
        function chosen(one) { return ticked[one.key] ?? !risky(one); }
        onAboutToShow: { later = store.pendingCount > 0; ticked = ({}); stale = false; }
        function accept() {
            // Removed or changed since the search: left alone.
            const wanted = fresh.filter(one => updates.chosen(one) && store.status(one.key, "") === "" && root.other(one.key, false));
            // Never closes without a word.
            stale = wanted.length === 0;
            if (stale)
                return;
            close();
            wanted.forEach(one => store.useBranch(one.key, one.branch));
            root.toggle(wanted.map(one => one.key));
            if (!later)
                root.applyAsked();
        }

        contentItem: Column {
            spacing: 14
            Text {
                width: parent.width
                text: updates.fresh.length > 0 ? Tr.t("updatesTitle").arg(updates.fresh.length) : Tr.t(updates.failed.length > 0 ? "updatesUnsure" : "updatesNone")
                color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap
            }
            Text { visible: updates.fresh.length > 0; width: parent.width; text: Tr.t(updates.later ? "updatesLater" : "updatesText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Flickable {
                visible: contentHeight > 0
                width: parent.width
                height: Math.min(contentHeight, root.Window.height - 280)
                contentHeight: summary.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { }
                Column {
                    id: summary
                    width: parent.width - 12
                    spacing: 10
                    Repeater {
                        model: updates.fresh.concat(updates.failed)
                        Rectangle {
                            id: line
                            required property var modelData
                            readonly property bool fresh: modelData.state === "new"
                            width: summary.width
                            height: about.implicitHeight + 28
                            radius: 14
                            color: theme.card
                            readonly property bool risky: fresh && updates.risky(modelData)
                            readonly property bool ticked: fresh && updates.chosen(modelData)
                            border.width: risky && !ticked ? 2 : 1
                            border.color: ticked ? theme.colors.accent : risky ? theme.colors.warning : theme.colors.border
                            function tick(value) { updates.ticked = Object.assign({}, updates.ticked, { [modelData.key]: value }); }
                            // The whole card ticks the box.
                            MouseArea { anchors.fill: parent; enabled: line.fresh; cursorShape: Qt.PointingHandCursor; onClicked: line.tick(!line.ticked) }
                            Column {
                                id: about
                                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
                                spacing: 4
                                readonly property string heading: line.modelData.name + (line.modelData.branch ? "  ·  " + line.modelData.branch : "")
                                Check {
                                    visible: line.fresh
                                    width: parent.width
                                    text: about.heading
                                    checked: line.ticked
                                    onToggled: line.tick(checked)
                                }
                                Text { visible: !line.fresh; width: parent.width; text: about.heading; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                                Text { visible: line.risky; width: parent.width; text: Tr.t("updatesRisk"); color: theme.colors.warning; font.pixelSize: 12; wrapMode: Text.WordWrap }
                                Text {
                                    visible: line.fresh
                                    width: parent.width
                                    readonly property bool renamed: line.modelData.version !== line.modelData.oldVersion
                                    text: !line.fresh ? "" : (renamed ? line.modelData.oldVersion + "  →  " + line.modelData.version : line.modelData.from.slice(0, 7) + "  →  " + line.modelData.to.slice(0, 7))
                                          + "  ·  " + new Date(line.modelData.date).toLocaleDateString(Qt.locale(), Locale.ShortFormat)
                                    color: theme.colors.accent; font.pixelSize: 13; elide: Text.ElideRight; textFormat: Text.PlainText
                                }
                                Text {
                                    visible: line.fresh
                                    width: parent.width
                                    text: !line.fresh ? "" : line.modelData.changes.map(change => "•  " + change).join("\n")
                                          + (line.modelData.known && line.modelData.count > 3 ? "\n" + Tr.t("updatesMore").arg(line.modelData.count - 3) : "")
                                    color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.2; wrapMode: Text.Wrap; textFormat: Text.PlainText
                                }
                                Text {
                                    visible: text !== ""
                                    width: parent.width
                                    text: !line.fresh ? Tr.t("fl-" + line.modelData.problem)
                                        : [line.modelData.known ? "" : Tr.t("updatesFar"), store.newCaches(line.modelData.project, line.modelData.caches).length > 0 ? Tr.t("updatesCache") : ""].filter(part => part).join("\n")
                                    color: line.fresh ? theme.colors.warning : theme.colors.danger; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }
            }
            Text {
                visible: updates.stale || updates.fresh.some(one => updates.risky(one))
                opacity: updates.stale || !updates.fresh.some(one => updates.chosen(one)) ? 1 : 0 // keeps its place: the button must not move
                width: parent.width
                text: Tr.t(updates.stale ? "updatesStale" : "updatesTick")
                color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap
            }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t(updates.fresh.length > 0 ? "cancel" : "close"); onClicked: updates.close() }
                PushButton { visible: updates.fresh.length > 0; enabled: store.configured && updates.fresh.some(one => updates.chosen(one)); text: Tr.t("update"); onClicked: updates.accept() }
            }
        }
    }

    Sheet {
        id: everything
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("allTitle").arg(root.available.length); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("allText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: everything.close() }
                PushButton { text: Tr.t("flakeAll"); onClicked: { everything.close(); root.choose(root.available); } }
            }
        }
    }

    Sheet {
        id: cache
        property var keys: []
        property string project
        property var all: []
        property var fresh: []
        function ask(keys, project, all, fresh) {
            cache.keys = keys;
            cache.project = project;
            cache.all = all;
            cache.fresh = fresh;
            agree.checked = false;
            open();
        }

        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("cacheTitle"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("cacheText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Rectangle {
                width: parent.width
                height: servers.implicitHeight + 24
                radius: 12
                color: theme.card
                Text { id: servers; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 } text: cache.fresh.join("\n"); color: theme.colors.text; font.pixelSize: 13; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
            }
            Text { width: parent.width; text: Tr.t("cacheRisk"); color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Check { id: agree; width: parent.width; text: Tr.t("cacheAgree") }
            Text { width: parent.width; text: Tr.t("cacheWithout"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: cache.close() }
                PushButton {
                    text: Tr.t("install")
                    onClicked: {
                        store.useCaches(cache.project, agree.checked ? cache.all : []);
                        root.toggle(cache.keys);
                        cache.close();
                    }
                }
            }
        }
    }

    component Card: Rectangle {
        width: parent?.width ?? 0
        height: 74
        radius: 14
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
    }
    component Lines: Column {
        property alias title: first.text
        property alias text: second.text
        property alias tone: second.color
        spacing: 3
        Text { id: first; width: parent.width; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
        Text { id: second; width: parent.width; visible: text !== ""; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
    }
    component Tab: PushButton {
        property string name
        kind: root.tab === name && flakes.state === "idle" ? "primary" : "soft"
        onClicked: {
            flakes.close();
            root.tab = name;
        }
    }

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: content.implicitHeight + 24
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        Column {
            id: content
            width: root.width - 12
            spacing: 18

            Column {
                width: parent.width
                spacing: 6
                Text { text: Tr.t("flakes"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
                Text { width: parent.width; text: Tr.t("flakesText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            }

            Item {
                width: parent.width
                height: 40
                TextField {
                    id: field
                    ContextMenu.menu: null
                    ContextMenu.onRequested: place => EditMenu.show(field, place)
                    anchors { left: parent.left; right: start.left; rightMargin: 10 }
                    height: 40
                    leftPadding: 18
                    rightPadding: 18
                    placeholderText: Tr.t("flakeField")
                    Accessible.name: placeholderText
                    placeholderTextColor: theme.colors.textMuted
                    color: theme.colors.text
                    selectionColor: theme.colors.accent
                    selectedTextColor: theme.colors.onAccent
                    font.pixelSize: 14
                    onAccepted: root.add()
                    background: Rectangle {
                        radius: height / 2
                        color: theme.card
                        border.width: 1
                        border.color: field.activeFocus ? theme.colors.accent : theme.colors.border
                    }
                }
                PushButton { id: start; anchors.right: parent.right; height: 40; text: Tr.t(root.link ? "flakeOpen" : "flakeSearch"); onClicked: root.add() }
            }
            Text { width: parent.width; text: Tr.t("flakesCare"); color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap }

            Item {
                width: parent.width
                height: tabs.height
                Row {
                    id: tabs
                    visible: !choosing.visible || width + choosing.width + 16 <= parent.width // else the selection takes its place
                    spacing: 8
                    Tab { name: "search"; text: Tr.t("flakeSearch") }
                    Tab { name: "installed"; text: Tr.t("flakeInstalled") + (root.shown.length > 0 ? "  " + root.shown.length : "") }
                }
                Row {
                    anchors.right: parent.right
                    spacing: 8
                    visible: flakes.state === "idle" && root.tab === "installed"
                    onVisibleChanged: choosing.stop()
                    PushButton { visible: flakes.updatesLeft > 0; kind: "soft"; text: Tr.t("cancel") + "  " + flakes.updates.length + "/" + (flakes.updates.length + flakes.updatesLeft); onClicked: flakes.cancelUpdates() }
                    Selection {
                        id: choosing
                        visible: flakes.updatesLeft === 0 && store.flakes.length > 0
                        keys: { store.revision; return store.flakes.filter(key => store.status(key, "") === "installed"); }
                        onNext: keys => bulk.show(keys.map(key => ({ key: key, name: root.called(key), packageName: "" })))
                    }
                }
            }

            // ---- One Flake ---- //
            Column {
                visible: flakes.state !== "idle"
                width: parent.width
                spacing: 10
                Card {
                    Lines {
                        anchors { left: parent.left; leftMargin: 18; right: leave.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                        title: (flakes.found.project ?? "") + (flakes.found.version ? "  " + flakes.found.version : "")
                        text: flakes.state === "reading" ? Tr.t("flakeReading") : flakes.state === "ready" ? flakes.found.description ?? "" : ""
                    }
                    PushButton { id: leave; anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter } kind: "soft"; text: Tr.t(flakes.state === "reading" ? "cancel" : "close"); onClicked: flakes.close() }
                }
                Text { visible: flakes.state === "failed"; width: parent.width; text: visible ? Tr.t("fl-" + flakes.problem) : ""; color: theme.colors.danger; font.pixelSize: 14; wrapMode: Text.WordWrap }
                Text { visible: flakes.state === "failed" && flakes.problem === "read" && flakes.detail !== ""; width: parent.width; text: visible ? Tr.t("flakeSays").arg(flakes.detail) : ""; color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                Column {
                    visible: flakes.channels.length > 1
                    width: parent.width
                    spacing: 8
                    Text { topPadding: 8; text: Tr.t("flakeChannel"); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                    Flow {
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: flakes.channels
                            PushButton {
                                required property string modelData
                                required property int index
                                kind: modelData === flakes.channel ? "primary" : "soft"
                                text: modelData
                                onClicked: flakes.read(root.source(flakes.found.project) + (index === 0 ? "" : "/" + modelData) + (flakes.found.folder ? "?dir=" + flakes.found.folder : ""))
                            }
                        }
                    }
                }
                Text { visible: modules.count > 0; topPadding: 8; text: Tr.t("flakeModule"); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                Repeater {
                    id: modules
                    model: flakes.state === "ready" ? flakes.found.modules.filter(key => store.home || !root.parts(key).home) : []
                    Card {
                        id: module
                        required property string modelData
                        required property int index
                        readonly property var flake: root.parts(modelData)
                        readonly property string status: { store.revision; return store.status(modelData, ""); }
                        readonly property bool old: { store.revision; return root.other(modelData, false) !== ""; }
                        Lines {
                            anchors { left: parent.left; leftMargin: 18; right: configure.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                            title: module.flake.name + (module.flake.label === "default" ? "" : "  ·  " + module.flake.label) + (module.flake.home ? "  (Home Manager)" : "")
                            text: Tr.t(module.flake.home ? "flakeModuleHome" : "flakeModuleText")
                        }
                        PushButton {
                            id: configure
                            anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
                            enabled: store.configured && store.modules
                            kind: module.status || module.index > 0 ? "soft" : "primary"
                            text: Tr.t(module.status === "installed" ? "setTitle" : module.status ? "cancel" : module.old ? "update" : "flakeConfigure")
                            onClicked: module.status === "adding" || module.status === "removing" ? store.toggle(module.modelData) : root.configure(module.modelData)
                        }
                    }
                }
                Text { visible: modules.count > 0 && store.configured && !store.modules; width: parent.width; text: Tr.t("flakeModuleOld"); color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
                Row {
                    visible: flakes.state === "ready" && flakes.found.packages.length > 1
                    spacing: 8
                    PushButton { kind: root.selecting ? "primary" : "soft"; enabled: store.configured; text: Tr.t(root.selecting ? "flakeSelected" : "flakeSelect"); onClicked: root.selecting = !root.selecting }
                    PushButton { kind: "soft"; enabled: store.configured && root.available.length > 0; text: Tr.t("flakeAll"); onClicked: everything.open() }
                }
                Repeater {
                    model: flakes.state === "ready" ? flakes.found.packages : []
                    Column {
                        id: entry
                        required property var modelData
                        required property int index
                        readonly property string status: { store.revision; return store.status(modelData.key, ""); }
                        readonly property string old: { store.revision; return root.other(modelData.key, false); }
                        width: parent.width
                        spacing: 10
                        Text { readonly property int part: flakes.found.packages.length - flakes.found.parts; visible: entry.index < 2 || entry.index === part; topPadding: 8; text: Tr.t(entry.index === part ? "flakeParts" : entry.index > 0 ? "flakeOthers" : modules.count > 0 ? "flakeAlone" : "flakeMain"); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Card {
                            readonly property bool boxed: root.selecting && (entry.status === "" || entry.status === "adding")
                            id: choice
                            border.color: boxed && entry.status ? theme.colors.accent : theme.colors.border
                            MouseArea { anchors.fill: parent; enabled: choice.boxed; cursorShape: Qt.PointingHandCursor; onClicked: root.choose([entry.modelData.key]) }
                            Check {
                                visible: choice.boxed
                                width: 24
                                anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
                                Accessible.name: entry.modelData.name
                                checked: entry.status === "adding"
                                nextCheckState: () => checkState // only the list decides
                                onClicked: root.choose([entry.modelData.key])
                            }
                            Lines {
                                anchors { left: parent.left; leftMargin: 18; right: choose.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                                title: entry.modelData.name + (entry.modelData.version ? "  " + entry.modelData.version : "")
                                text: [entry.modelData.attribute === "default" ? "" : entry.modelData.attribute, entry.modelData.description].filter(part => part).join("  ·  ")
                            }
                            PushButton {
                                id: choose
                                visible: !choice.boxed
                                anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
                                enabled: store.configured
                                kind: entry.status === "installed" ? "danger" : entry.status ? "soft" : "primary"
                                text: Tr.t(entry.status === "installed" ? "remove" : entry.status ? "cancel" : entry.old ? (flakes.channel, (store.branches[entry.old] ?? "") === flakes.followed() ? "update" : "flakeSwitch") : "install")
                                onClicked: entry.status === "installed" ? root.remove(entry.modelData.key) : root.choose([entry.modelData.key])
                            }
                        }
                    }
                }
            }

            // ---- Search ---- //
            Column {
                visible: flakes.state === "idle" && root.tab === "search"
                width: parent.width
                spacing: 10
                Text {
                    visible: text !== ""
                    width: parent.width
                    text: flakes.searching ? Tr.t("loading") : flakes.searchProblem ? Tr.t("fl-" + flakes.searchProblem) : flakes.results.length === 0 ? Tr.t("flakeNothing") : ""
                    color: flakes.searchProblem ? theme.colors.danger : theme.quiet
                    font.pixelSize: 14
                }
                Grid {
                    id: findings
                    width: parent.width
                    columns: grid.columns
                    spacing: grid.spacing
                    Repeater {
                        model: flakes.searching ? [] : flakes.results
                        FlakeResult {
                            required property var modelData
                            width: (findings.width - findings.spacing * (findings.columns - 1)) / findings.columns
                            result: modelData
                            onOpened: flakes.read(result.project)
                        }
                    }
                }
            }

            // ---- Installed ---- //
            Text { visible: grid.visible && root.shown.length === 0; text: Tr.t("flakeNone"); color: theme.quiet; font.pixelSize: 14 }
            Grid {
                id: grid
                visible: flakes.state === "idle" && root.tab === "installed"
                width: parent.width
                columns: Math.max(1, Math.floor((width + spacing) / 302))
                spacing: 12
                Repeater {
                    model: root.tab === "installed" ? root.shown : []
                    FlakeCard {
                        required property string modelData
                        readonly property string old: { store.revision; return fixed ? "" : root.other(modelData, true); }
                        width: (grid.width - grid.spacing * (grid.columns - 1)) / grid.columns
                        key: modelData
                        fixed: modelData === "service:flatpak"
                        flake: fixed ? { name: "nix-flatpak", label: "default", project: "gmodena/nix-flatpak", version: "", module: true } : root.parts(modelData)
                        // A new version has no picture before its rebuild: the one of the old version stays.
                        picture: {
                            store.revision;
                            pictures.revision;
                            const found = Object.assign({}, store.picture(old || modelData));
                            // The rebuild found nothing in the flake: the web is asked, once.
                            if (!found.icon)
                                found.icon = pictures.find(flake.project, flake.label, flake.version, found.name ?? "", found.homepage ?? "");
                            return found;
                        }
                        checking: root.checking === modelData
                        selection: choosing
                        onUpdateAsked: root.check([modelData])
                        onSettingsAsked: fixed ? root.serviceAsked("flatpak") : root.configure(modelData)
                        onRemoveAsked: fixed ? root.flatpakRemoveAsked() : root.remove(modelData)
                        onVersionsAsked: flakes.read(root.source(flake.project) + (store.branches[modelData] ? "/" + store.branches[modelData] : "") + flake.folder)
                    }
                }
            }
        }
    }
    // Flatpak comes from a flake too: it is with the others, even if the list keeps it with the services.
    readonly property var shown: { store.revision; return store.flakes.concat(["", "system"].includes(store.status("service:flatpak", "")) ? [] : ["service:flatpak"]); }
    property string checking: "" // the only one that is looked at, empty for all of them
    function check(keys) {
        flakes.checkUpdates(keys, store.branches);
        checking = keys.length === 1 ? keys[0] : ""; // after: a new search first says that the last one ended
    }
    Connections { target: flakes; function onUpdated() { if (flakes.updatesLeft === 0) root.checking = ""; } }
    function watch() {
        if (tab === "installed")
            flakes.watch(store.flakes, store.branches);
    }
    onTabChanged: watch()
    Component.onCompleted: {
        watch();
        if (flakes.results.length === 0)
            flakes.search("");
    }
}
