import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    property string appKey
    property var app: ({})
    property var nixDetails: ({})
    signal closed()
    signal serviceAsked(string id)
    signal opened(string key)

    onAppKeyChanged: {
        app = appKey ? catalog.app(appKey) : {};
        scroll.contentY = 0;
        chosen = "";
        wanted = "";
        refused = "";
        seen = {};
        editions.shown = (app.editions ?? []).some(edition => store.status("nix:" + edition.attribute, edition.packageName) !== "");
        look();
        permissions.read(app.flatpak ?? "");
    }


    // ---- Channel ---- //
    readonly property string nixKey: app.attribute ? "nix:" + app.attribute : ""
    readonly property string nixStatus: { store.revision; return nixKey ? store.status(nixKey, app.packageName ?? "") : ""; }
    readonly property bool fixed: nixStatus === "system" || store.followsSystem(nixKey)
    // The channel of this application. Before it is installed, the one on screen until another one is picked here.
    readonly property string channel: { store.revision; channels.active; return fixed ? channels.shown("") : nixStatus === "" ? chosen || channels.active : channels.shown(store.channel(nixKey)); }
    property string chosen
    property string wanted // asked, before an installed application goes there
    property string refused
    property var seen: ({}) // the answers, by channel
    onChannelChanged: look()

    function look() {
        nixDetails = seen[channel] ?? {};
        if (nixKey && !seen[channel])
            store.examine([nixKey], channel);
    }
    function pick(name) {
        refused = "";
        wanted = "";
        if (name === channel)
            return;
        if (nixStatus === "") {
            chosen = name;
        } else {
            wanted = name;
            store.examine([nixKey], name);
        }
    }
    Connections {
        target: store
        function onExamined(keys, channel, answer) {
            if (keys.length !== 1 || keys[0] !== root.nixKey)
                return;
            const details = answer[root.nixKey];
            if (details)
                root.seen = Object.assign({}, root.seen, { [channel]: details });
            if (channel === root.wanted) {
                root.wanted = "";
                root.refused = !details ? "channelNoAnswer" : Tr.obstacle(details) === "missing" ? "selectMissing" : Tr.obstacle(details);
                if (!root.refused)
                    store.useChannel([root.nixKey], channel);
            } else if (channel === root.channel) {
                root.nixDetails = details ?? { silent: true };
            }
        }
    }
    // An application that was just installed has permissions too.
    Connections {
        target: store
        function onStateChanged() { if (store.state === "done") permissions.read(root.app.flatpak ?? ""); }
    }
    Connections {
        target: catalog
        function onChanged() { if (root.appKey) root.app = catalog.app(root.appKey); }
    }

    RemoveApp { id: removal }

    readonly property string blocked: Tr.obstacle(nixDetails) || (nixDetails.silent && channel !== channels.active ? "channelNoAnswer" : "")
    readonly property string homepage: app.homepage || nixDetails.homepage || ""

    // ---- Advice ---- //
    readonly property string flathubStatus: { store.revision; return app.flatpak ? store.status("flathub:" + app.flatpak, "") : ""; }
    // Nothing to advise with only one source, or when one is already there.
    readonly property string advised: !app.attribute || !app.flatpak || app.missing || store.flathubProblem || nixStatus || flathubStatus ? "" : app.flathubFirst || blocked ? "flathub" : "nix"

    component Source: Rectangle {
        id: source
        readonly property bool advised: root.advised === (nix ? "nix" : "flathub")
        property string twin // the other source, when the application already comes from it
        property string key
        property string packageName
        property string title
        property string subtitle
        property string version
        property color tone
        property string problem
        readonly property bool movable: status === "system" && store.canTakeOver(key, root.nixDetails.path ?? "")
        readonly property bool nix: key.startsWith("nix:")
        readonly property bool moving: { store.revision; return nix && store.moving(key); }
        readonly property string status: { store.revision; return store.status(key, packageName); }
        readonly property bool openable: { store.revision; return ["installed", "system"].includes(status) && store.canOpen(key, packageName); }

        width: parent.width
        height: Math.max(picker.visible ? 84 : 74, about.implicitHeight + 28)
        radius: 14
        color: theme.card
        border.width: 1
        border.color: advised ? theme.colors.accent : theme.colors.border

        Rectangle { x: 18; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: source.tone }
        Column {
            id: about
            anchors { left: parent.left; leftMargin: 40; right: tryOut.visible ? tryOut.left : action.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 3
            Badge { visible: source.advised; text: Tr.t("advised"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
            // The list goes below when the version has no room beside it.
            Flow {
                width: parent.width
                bottomPadding: picker.visible ? 4 : 0
                spacing: picker.visible ? 12 : 0
                Text { id: name; height: picker.visible ? picker.height : implicitHeight; verticalAlignment: Text.AlignVCenter; text: source.title + (source.version ? "  " + source.version : ""); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight; width: Math.min(implicitWidth, parent.width) }
                ChannelPicker {
                    id: picker
                    visible: source.nix && !root.fixed && source.status !== "removing" && channels.available.length > 1
                    enabled: !["building", "activating", "password"].includes(store.state)
                    current: root.wanted || root.channel
                    onPicked: channel => root.pick(channel)
                }
            }
            Text {
                width: parent.width
                readonly property string warning: source.problem || (source.nix ? root.refused : "")
                text: source.nix && root.wanted ? Tr.t("channelAsking") : warning ? Tr.t(warning) : source.movable ? Tr.t("takeOverText") : source.status === "system" ? Tr.t("inConfigText")
                    : source.nix && !root.fixed && source.status === "installed" ? Tr.t(source.moving ? "channelMoving" : "channelFrom").arg(store.channelName(source.key)) : source.twin ? Tr.t("twin").arg(source.twin) : source.subtitle
                color: warning && !(source.nix && root.wanted) ? theme.colors.warning : theme.colors.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
        }
        PushButton {
            id: tryOut
            visible: source.openable || (source.nix && source.status === "" && !source.problem)
            anchors { right: action.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            kind: source.openable ? "primary" : "soft"
            text: Tr.t(source.openable ? "openApp" : "try")
            enabled: source.openable || trial.state !== "getting"
            onClicked: source.openable ? store.open(source.key, source.packageName) : trial.start(store.flake, store.address(root.channel), root.app.attribute)
        }
        PushButton {
            id: action
            anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
            kind: source.status === "" ? (source.twin || (root.advised && !source.advised) ? "soft" : "primary") : source.status === "installed" ? "danger" : "soft"
            text: source.status === "" ? Tr.t("install") : source.status === "installed" ? Tr.t("remove")
                : source.movable ? Tr.t("takeOver") : source.status === "system" ? Tr.t("inConfig") : Tr.t("undo")
            enabled: store.configured && (source.status !== "system" || source.movable) && !(source.problem && source.status === "")
                     && !["building", "activating", "password"].includes(store.state)
            onClicked: {
                if (source.status !== "installed") {
                    const channel = root.channel;
                    store.toggle(source.key);
                    if (source.nix && !root.fixed)
                        store.useChannel([source.key], channel);
                }
                else
                    removal.ask(source.key, root.app.name ?? source.key, source.packageName, paths => { store.toggle(source.key); leftovers.plan(source.key, paths); });
            }
        }
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        clip: true
        contentHeight: content.implicitHeight + 24
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        Column {
            id: content
            width: scroll.width - 12
            spacing: 22

            PushButton { kind: "soft"; text: "‹  " + Tr.t("back"); onClicked: root.closed() }

            Row {
                width: parent.width
                spacing: 22
                AppIcon { width: 96; height: 96; source: root.app.icon || (pictures.revision, store.revision, root.nixKey ? pictures.application(root.nixKey, root.app.packageName ?? "", true) : ""); kind: root.app.kind ?? "package" }
                Column {
                    width: parent.width - 118
                    spacing: 6
                    Text { width: parent.width; text: root.app.name ?? ""; color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold; elide: Text.ElideRight; textFormat: Text.PlainText }
                    Text { width: parent.width; text: root.app.summary ?? ""; color: theme.quiet; font.pixelSize: 15; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    Flow {
                        width: parent.width
                        spacing: 8
                        topPadding: 4
                        Badge { width: Math.min(implicitWidth, parent.width); visible: !!root.app.developer; text: root.app.developer ?? "" }
                        Badge { visible: !!root.app.verified; text: Tr.t("verified"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
                        Badge { visible: !!root.nixDetails.unfree; text: Tr.t("unfree"); tone: theme.colors.warning; fill: theme.colors.warningSoft }
                    }
                }
            }

            ServiceHint {
                visible: service !== ""
                width: parent.width
                service: root.app.attribute ? services.behind(root.app.attribute) : ""
                onAsked: id => root.serviceAsked(id)
            }

            Column {
                width: parent.width
                spacing: 10
                Source {
                    visible: !!root.app.attribute
                    key: "nix:" + (root.app.attribute ?? "")
                    packageName: root.app.packageName ?? ""
                    title: "Nix"
                    version: root.nixDetails.version ?? (root.channel === channels.active && !["installed", "removing"].includes(root.nixStatus) ? root.app.nixVersion ?? "" : "")
                    subtitle: root.fixed ? Tr.t("channelSystem") : Tr.t(root.advised === "nix" ? "adviceNix" : root.advised ? "otherNix" : root.app.parent ? "ed-" + root.app.edition : "nixText") + (root.advised ? "" : "  ·  " + (channels.active, channels.name(root.channel)))
                    twin: root.nixStatus === "" && root.flathubStatus !== "" ? "Flathub" : ""
                    tone: theme.colors.accent
                    problem: root.blocked
                }
                Source {
                    visible: !!root.app.flatpak
                    key: "flathub:" + (root.app.flatpak ?? "")
                    title: "Flathub"
                    version: root.app.flatpakVersion ?? ""
                    subtitle: Tr.t(root.advised === "nix" ? "otherFlathub" : !root.advised ? "flathubText" : root.app.flathubFirst ? "adviceAuthors" : "adviceBlocked")
                    twin: root.flathubStatus === "" && root.nixStatus !== "" ? "Nix" : ""
                    tone: theme.colors.second
                    problem: store.flathubProblem || (root.app.missing ? "missing" : "")
                }
            }

            // ---- Try ---- //
            Item {
                visible: !!root.app.attribute && trial.attribute === root.app.attribute && trial.state !== "idle"
                width: parent.width
                height: Math.max(tried.implicitHeight, 38)
                Text {
                    id: tried
                    anchors { left: parent.left; right: stop.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    text: Tr.t("try-" + trial.state) + (trial.state === "terminal" ? "\nnix shell nixpkgs" + (channels.active, "/" + channels.name(root.channel)) + "#" + trial.attribute : "")
                    color: trial.state === "failed" ? theme.colors.warning : theme.quiet
                    font.pixelSize: 13
                    lineHeight: 1.2
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                }
                PushButton { id: stop; anchors { right: parent.right; verticalCenter: parent.verticalCenter } kind: "soft"; text: Tr.t(trial.state === "getting" ? "cancel" : "close"); onClicked: trial.cancel() }
            }

            // ---- Editions ---- //
            Flow {
                visible: !!root.app.parent
                width: parent.width
                spacing: 12
                Text { height: usual.height; verticalAlignment: Text.AlignVCenter; text: Tr.t("edOf").arg(root.app.parent ?? ""); color: theme.quiet; font.pixelSize: 13 }
                PushButton { id: usual; kind: "soft"; text: Tr.t("edUsual"); onClicked: root.opened("nix:" + root.app.parent) }
            }
            Column {
                id: editions
                property bool shown: false
                visible: (root.app.editions ?? []).length > 0
                width: parent.width
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("editions") + "  ·  " + (root.app.editions ?? []).length + (editions.shown ? "  ▴" : "  ▾"); onClicked: editions.shown = !editions.shown }
                Text { visible: editions.shown; width: parent.width; text: Tr.t("editionsText"); color: theme.quiet; font.pixelSize: 13; wrapMode: Text.WordWrap }
                Rectangle {
                    visible: editions.shown
                    width: parent.width
                    height: list.implicitHeight + 16
                    radius: 14
                    color: theme.card
                    border.width: 1
                    border.color: theme.colors.border
                    Column {
                        id: list
                        anchors { left: parent.left; right: parent.right; margins: 8; verticalCenter: parent.verticalCenter }
                        Repeater {
                            model: editions.shown ? root.app.editions : []
                            AbstractButton {
                                id: edition
                                required property var modelData
                                width: list.width
                                implicitHeight: 48
                                Accessible.name: modelData.name
                                onClicked: root.opened(modelData.key)
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                background: Rectangle { radius: 10; color: edition.hovered || edition.visualFocus ? theme.cardHover : "transparent" }
                                contentItem: Item {
                                    Column {
                                        anchors { left: parent.left; right: state.left; leftMargin: 10; rightMargin: 10; verticalCenter: parent.verticalCenter }
                                        spacing: 2
                                        Text { width: parent.width; text: edition.modelData.name + "  " + edition.modelData.nixVersion; color: theme.colors.text; font.pixelSize: 13; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                                        Text { width: parent.width; text: Tr.t("ed-" + edition.modelData.edition); color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight }
                                    }
                                    StatusBadges { id: state; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } width: 90; app: edition.modelData; sources: false }
                                }
                            }
                        }
                    }
                }
            }

            // ---- Permissions ---- //
            Column {
                visible: !!root.app.flatpak && permissions.id === root.app.flatpak && permissions.items.length > 0
                width: parent.width
                spacing: 10
                Text { text: Tr.t("permissions"); color: theme.colors.text; font.pixelSize: 17; font.weight: Font.DemiBold }
                Text { width: parent.width; text: Tr.t(permissions.failed ? "permissionsFailed" : "permissionsText"); color: permissions.failed ? theme.colors.warning : theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
                Rectangle {
                    width: parent.width
                    height: rows.implicitHeight + 32
                    radius: 14
                    color: theme.card
                    border.width: 1
                    border.color: theme.colors.border
                    Column {
                        id: rows
                        anchors { left: parent.left; right: parent.right; margins: 18; verticalCenter: parent.verticalCenter }
                        spacing: 14
                        Repeater {
                            model: permissions.items
                            Column {
                                id: permission
                                required property var modelData
                                readonly property string about: Tr.words["pmText-" + modelData.name] ? Tr.t("pmText-" + modelData.name) : ""
                                // Everything includes the home folder.
                                readonly property bool included: modelData.name === "home" && permissions.items.some(item => item.name === "host" && item.on)
                                width: rows.width
                                spacing: 3
                                Check {
                                    width: parent.width
                                    enabled: !permission.included
                                    opacity: enabled ? 1 : 0.45
                                    checked: permission.modelData.on || permission.included
                                    text: Tr.words["pm-" + permission.modelData.name] ? Tr.t("pm-" + permission.modelData.name)
                                        : Tr.t("pmFolder").arg(permission.modelData.name) + (permission.modelData.value.endsWith(":ro") ? "  ·  " + Tr.t("pmReadOnly") : "")
                                    onToggled: permissions.set(permission.modelData.kind, permission.modelData.name, checked)
                                }
                                Text { visible: text !== ""; leftPadding: 36; width: parent.width; text: permission.about; color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap }
                            }
                        }
                    }
                }
            }

            ListView {
                visible: count > 0
                width: parent.width
                height: 270
                orientation: ListView.Horizontal
                spacing: 12
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.app.screenshots ?? []
                delegate: Rectangle {
                    id: shot
                    required property string modelData
                    width: picture.status === Image.Ready ? 270 * picture.implicitWidth / Math.max(1, picture.implicitHeight) : 440
                    height: 270
                    radius: 12
                    color: theme.card
                    Image { id: picture; anchors.fill: parent; source: shot.modelData; asynchronous: true; fillMode: Image.PreserveAspectFit; mipmap: true }
                }
            }

            Text { width: Math.min(parent.width, 820); visible: text !== ""; text: root.app.description ?? ""; color: theme.colors.text; font.pixelSize: 14; lineHeight: 1.3; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
            PushButton {
                visible: /^https?:\/\//.test(root.homepage)
                kind: "soft"
                text: Tr.t("website")
                onClicked: Qt.openUrlExternally(root.homepage)
            }
        }
    }
}
