import QtQuick
import QtQuick.Controls.Basic

// The window of every application of the family: app.id says which one, and so its pages.
ApplicationWindow {
    id: window

    readonly property bool inStore: app.id === "nihility-store"
    readonly property bool inCustomisation: app.id === "nihility-customisation"
    readonly property bool inGaming: app.id === "nihility-gaming"
    // These two change nothing in the system: no search at the top, nor button to rebuild.
    readonly property bool light: inCustomisation || inGaming
    // The pages of the menu, with their picture. The first one opens with the window.
    readonly property var pagesHere: ({
        "nihility-store": [["discover", "home"], ["browse", "grid"], ["flakes", "flake"], ["appimages", "package"], ["installed", "check"]],
        "nihility-center": [["overview", "computer"]].concat(updates.available ? [["updates", "sync"]] : [], [["defaults", "open"], ["backup", "backup"], ["files", "document"], ["storage", "disk"]]),
        "nihility-customisation": !compositor.available ? [] : stylePages.concat(compositorPages),
        "nihility-gaming": [["protons", "package"], ["presets", "rocket"], ["games", "game"], ["variables", "settings"], ["shaders", "chip"], ["recap", "star"]]
    })[app.id]
    // The two parts of Nihility Customisation: the colors and the drawings, then how Niri or Umbriel works.
    readonly property var stylePages: [["look", "drop"]].concat(templates.shell ? [["matugen", "palette"]] : [], [["iconset", "folder"], ["pointer", "pointer"], ["looks", "image"]])
    readonly property var compositorPages: [["windows", "columns"], ["rules", "rule"], ["motion", "motion"]].concat(screens.available ? [["screens", "screens"]] : [], [["input", "mouse"], ["shortcuts", "keyboard"], ["startup", "rocket"]])
    readonly property var systemPages: inStore ? [["services", "power"], ["desktops", "desktop"]] : []
    function has(name) { return pagesHere.concat(systemPages).some(entry => entry[0] === name); }

    // What the windows over the page show blurred behind them, see Glass.qml.
    readonly property Item backdrop: scene
    // NihilityOS changes its version: the menu waits, and the window opens again on that page.
    readonly property bool updating: store.task === "update" || store.task === "goback"
    readonly property bool held: updating && ["building", "activating", "password", "cancelling"].includes(store.state)
    property string page: updating && has("updates") ? "updates" : has(app.page.split("/")[0]) ? app.page.split("/")[0] : pagesHere[0]?.[0] ?? ""
    property string opened: ""
    property var visited: [] // the pages before this one
    property string wantedService: ""
    property string wantedFlake: app.page.split("/")[1] ?? "" // a link typed in the search at the top, or "installed"
    readonly property string query: (inStore ? search : seek).text.trim()
    readonly property bool ready: catalog.count > 0
    readonly property Component results: inStore ? storeResults : foundPage // of a search
    readonly property bool narrow: width < 820 // beside other windows: the menu only keeps its drawings
    readonly property bool small: narrow || theme.menuFolded // the same when the person asks for it
    property bool spread: false // and it opens over the page
    readonly property bool slim: small && !spread
    onNarrowChanged: spread = false
    readonly property var tuned: ["look", "windows", "pointer", "input"] // the pages of settings of Niri or Umbriel

    // On a small screen, room is left for the bar. Never below the minimum: without a screen, its size is 0.
    width: Math.max(minimumWidth, Math.min(1280, Screen.width - 40))
    height: Math.max(minimumHeight, Math.min(800, Screen.height - 100))
    minimumWidth: 560
    minimumHeight: 520
    visible: true
    title: app.name
    color: "transparent"
    onClosing: close => { close.accepted = false; app.closeWindow(); }
    Component.onCompleted: {
        // Chosen once: a screen that leaves or comes does not change the window.
        width = width;
        height = height;
        if (inStore)
            appimages.restoreAll();
    }
    // Also when the window comes back from the tray.
    onVisibleChanged: if (visible && inGaming) protons.refresh()
    Connections { target: app; function onPageAsked(page) {
        const [name, part] = page.split("/");
        if (!window.has(name) || window.held)
            return;
        window.go(name);
        window.wantedFlake = part ?? "";
    } }

    // With the keyboard, the page follows what is chosen.
    onActiveFocusItemChanged: {
        const item = activeFocusItem;
        if (item && [Qt.TabFocusReason, Qt.BacktabFocusReason].includes(item.focusReason))
            Qt.callLater(reveal, item);
    }
    function reveal(item) {
        for (let page = item?.parent ?? null; page; page = page.parent) {
            if (!(page instanceof Flickable) || !page.interactive || page.contentHeight <= page.height)
                continue;
            const margin = Math.max(0, Math.min(24, (page.height - item.height) / 2));
            const top = item.mapToItem(page, 0, 0).y;
            const move = top < margin ? top - margin : Math.max(0, Math.min(top - margin, top + item.height + margin - page.height));
            page.contentY = Math.max(page.originY, Math.min(page.originY + page.contentHeight - page.height, page.contentY + move));
        }
    }
    // The list where the keyboard is, or the largest one of the page.
    function roller() {
        const rolls = item => item instanceof Flickable && item.visible && item.interactive && item !== roll && item.contentHeight > item.height;
        for (let item = activeFocusItem; item; item = item.parent)
            if (rolls(item))
                return item;
        let best = null;
        const look = item => {
            if (rolls(item) && (!best || item.width * item.height > best.width * best.height))
                best = item;
            if (item.visible)
                item.children.forEach(look);
        };
        look(main);
        return best;
    }
    function rollTo(place) {
        const page = roller();
        if (page)
            page.contentY = Math.max(page.originY, Math.min(page.originY + page.contentHeight - page.height, place(page)));
    }
    // The second argument only makes the answer follow the changes of the list.
    function statusOf(item, revision) {
        if (!item)
            return "";
        const nix = item.attribute ? store.status("nix:" + item.attribute, item.packageName ?? "") : "";
        const flathub = item.flatpak ? store.status("flathub:" + item.flatpak, "") : "";
        return nix && nix !== "system" ? nix : flathub || nix;
    }
    function changeTheme(id) {
        const taken = scene.grabToImage(result => {
            oldTheme.grab = result;
            oldTheme.source = result.url;
            theme.choice = id;
            // The animator only gives the opacity back at the end, so the picture is shown first.
            oldTheme.opacity = 1;
            blend.restart();
        });
        if (!taken)
            theme.choice = id;
    }
    // They are used as soon as they are there.
    function installIcons(id, key, dark) {
        saveFirst.ask(() => {
            iconThemes.wishFor(id, dark);
            if (!store.pending.some(change => change.key === key))
                store.toggle(key);
            store.apply();
        }, { title: Tr.t("iconsetAdd").arg(Tr.iconName(id)), text: Tr.t("iconsetAddText") });
    }
    function openService(id) {
        go(services.items.find(item => item.id === id)?.group.match(/^(desktops|compositors|login)$/) ? "desktops" : "services");
        wantedService = id;
    }
    // The services that a search is about: their package alone would do nothing.
    function servicesFor(text) {
        const word = text.toLowerCase();
        return word.length < 3 ? [] : services.items.filter(item => Tr.has(Tr.t("sv-" + item.id), word) || item.packages.some(name => name.startsWith(word))).slice(0, 2);
    }
    // To another version of the system. The page of the updates follows it, when there is one.
    function goBack(entry) {
        saveFirst.ask(() => {
            if (has("updates"))
                go("updates");
            store.goBack(entry.number);
        }, {
            title: Tr.t(entry.newer ? "versionSureAgain" : "versionSure").arg(entry.date.toLocaleString(Qt.locale(), Tr.french ? "d MMMM, HH:mm" : "MMMM d, HH:mm")),
            text: Tr.t("versionSureText") + (entry.kept ? "" : "\n\n" + Tr.t("versionOnce"))
        });
    }
    function go(name) {
        wantedService = "";
        wantedFlake = "";
        search.clear();
        seek.clear();
        opened = "";
        spread = false;
        if (page !== name)
            visited = visited.concat(page).slice(-30);
        page = name;
    }
    // What was there before: closes the application on screen, then the search, then goes to the page before.
    function back() {
        if (wizard.needed || held)
            return;
        if (opened) {
            opened = "";
        } else if (query) {
            go(page);
        } else if (visited.length > 0) {
            const before = visited;
            go(before[before.length - 1]);
            visited = before.slice(0, -1);
        }
    }

    // The next page of the menu, or the one before.
    function turn(step) {
        const pages = pagesHere.concat(systemPages).map(entry => entry[0]);
        if (pages.length > 0)
            go(pages[(Math.max(0, pages.indexOf(page)) + step + pages.length) % pages.length]);
    }

    Shortcut { sequences: [StandardKey.Find]; enabled: window.inStore && !wizard.needed; onActivated: search.forceActiveFocus() }
    Shortcut { sequence: "Escape"; enabled: store.state === "idle" && window.inStore && (window.opened !== "" || search.text !== ""); onActivated: window.opened ? window.opened = "" : search.clear() }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; enabled: !wizard.needed && !window.held; onActivated: window.turn(1) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+PgUp"]; enabled: !wizard.needed && !window.held; onActivated: window.turn(-1) }
    Shortcut { sequences: [StandardKey.Find]; enabled: window.slim && window.inCustomisation && seek.finder; onActivated: { window.spread = true; seek.forceActiveFocus(); } }
    Shortcut { sequence: "Escape"; enabled: window.spread; onActivated: window.spread = false }
    Shortcut { sequence: "PgDown"; onActivated: window.rollTo(page => page.contentY + page.height * 0.9) }
    Shortcut { sequence: "PgUp"; onActivated: window.rollTo(page => page.contentY - page.height * 0.9) }
    Shortcut { sequence: "Home"; onActivated: window.rollTo(page => page.originY) }
    Shortcut { sequence: "End"; onActivated: window.rollTo(page => page.originY + page.contentHeight) }
    Shortcut { sequences: [StandardKey.Back]; onActivated: window.back() }
    Shortcut { sequences: [StandardKey.Close]; onActivated: app.closeWindow() }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; onActivated: app.quit() }

    // A category of the menu. Its title opens and closes it.
    component Section: Column {
        id: section
        property string name
        property string label: Tr.t("section-" + name)
        property var pages: []
        property var links: [] // to the other applications
        readonly property bool folded: theme.folded.includes(name)
        readonly property bool current: window.query === "" && pages.some(entry => entry[0] === window.page)

        width: parent.width
        spacing: 2

        AbstractButton {
            id: title
            property bool used: false
            width: parent.width
            height: 32
            text: section.label
            onClicked: {
                used = true;
                theme.fold(section.name);
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            Hint { shown: window.slim && title.hovered; x: title.width + 8; y: 3; text: section.label }
            background: Rectangle {
                radius: 10
                color: title.hovered ? theme.colors.surface : "transparent"
                border.width: title.visualFocus ? 2 : 0
                border.color: theme.colors.accent
                Behavior on color { ColorAnimation { duration: Motion.quick } }
                Ripple { control: title; radius: parent.radius }
            }
            contentItem: Item {
                Text {
                    visible: !window.slim
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: title.text
                    color: section.folded && section.current ? theme.colors.accent : theme.quiet
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                Icon {
                    anchors { right: parent.right; rightMargin: window.slim ? 14 : 10; verticalCenter: parent.verticalCenter }
                    width: 14
                    height: 14
                    name: "back"
                    color: theme.quiet
                    rotation: section.folded ? 180 : 270
                    Behavior on rotation { enabled: title.used; NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
                }
            }
        }
        Item {
            width: parent.width
            height: section.folded ? 0 : entries.implicitHeight
            opacity: section.folded ? 0 : 1
            visible: height > 0
            clip: true
            Behavior on height { enabled: title.used; NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
            Behavior on opacity { enabled: title.used; NumberAnimation { duration: Motion.normal; easing.type: Easing.InOutQuad } }
            Column {
                id: entries
                width: parent.width
                spacing: 4
                Repeater {
                    model: section.pages
                    NavItem { required property var modelData; page: modelData[0]; symbol: modelData[1] }
                }
                Repeater {
                    model: section.links
                    AbstractButton {
                        id: link
                        required property var modelData
                        width: parent.width
                        height: 42
                        text: modelData.name
                        onClicked: { window.spread = false; app.openOther(modelData.id); }
                        Hint { shown: window.slim && link.hovered; x: link.width + 8; y: 5; text: link.text }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: 11
                            color: link.hovered ? theme.colors.surface : "transparent"
                            border.width: link.visualFocus ? 2 : 0
                            border.color: theme.colors.accent
                            Behavior on color { ColorAnimation { duration: Motion.quick } }
                            Ripple { control: link; radius: parent.radius }
                        }
                        contentItem: Item {
                            Image { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26; source: link.modelData.logo; sourceSize: Qt.size(52, 52) }
                            Text { visible: !window.slim; x: 44; width: parent.width - 52; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: link.text; color: theme.quiet; font.pixelSize: 14; font.weight: Font.Medium }
                        }
                    }
                }
            }
        }
    }

    component NavItem: AbstractButton {
        id: nav
        property string page
        property string symbol
        readonly property bool active: window.page === page && window.query === ""

        width: parent.width
        height: 42
        text: Tr.t(page)
        onClicked: window.go(page)
        Hint { shown: window.slim && nav.hovered; x: nav.width + 8; y: 5; text: nav.text }
        onActiveChanged: if (active) Qt.callLater(roll.show, nav)
        Component.onCompleted: if (active) Qt.callLater(roll.show, nav)
        Connections { target: roll; enabled: nav.active; function onHeightChanged() { roll.show(nav); } function onContentHeightChanged() { roll.show(nav); } }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: 11
            color: nav.hovered && !nav.active ? theme.colors.surface : "transparent"
            Behavior on color { ColorAnimation { duration: Motion.quick } }
            Rectangle {
                anchors.centerIn: parent
                width: parent.width * (nav.active ? 1 : 0.7)
                height: parent.height
                radius: parent.radius
                color: Qt.tint(theme.colors.sidebar, theme.colors.accentSoft)
                opacity: nav.active ? 1 : 0
                Behavior on width { NumberAnimation { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } }
                Behavior on opacity { NumberAnimation { duration: Motion.quick } }
            }
            Ripple { control: nav; radius: parent.radius }
            border.width: nav.visualFocus ? 2 : 0
            border.color: theme.colors.accent
        }
        contentItem: Item {
            Icon { x: 12; anchors.verticalCenter: parent.verticalCenter; name: nav.symbol; color: nav.active ? theme.colors.accent : theme.quiet }
            Text { visible: !window.slim; x: 44; width: parent.width - 52; anchors.verticalCenter: parent.verticalCenter; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 11; elide: Text.ElideRight; text: nav.text; color: nav.active ? theme.colors.text : theme.quiet; font.pixelSize: 14; font.weight: nav.active ? Font.DemiBold : Font.Medium }
        }
    }

    Rectangle {
        id: scene
        anchors.fill: parent
        color: "transparent"
        TapHandler { acceptedButtons: Qt.BackButton; onTapped: window.back() } // the button on the side of a mouse

        // These two backgrounds are the most transparent. The cards are a little, see Theme::card.
        Rectangle {
            visible: !wizard.needed
            anchors { left: rail.right; right: parent.right; top: parent.top; bottom: parent.bottom }
            color: Qt.alpha(theme.colors.window, 1 - theme.transparency)
        }

        Item { id: rail; width: window.small ? 66 : 260; height: parent.height; Behavior on width { NumberAnimation { duration: Motion.quick; easing.type: Easing.OutCubic } } } // the place of the menu, even when it opens further
        Rectangle {
            z: 2
            anchors { left: rail.right; right: parent.right; top: parent.top; bottom: parent.bottom }
            color: "#000000"
            opacity: window.spread ? 0.5 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Motion.quick } }
            MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: window.spread = false; onWheel: wheel => wheel.accepted = true }
        }

        Rectangle {
            id: sidebar
            z: 3
            visible: !wizard.needed
            enabled: !window.held
            width: window.slim ? 66 : 260
            height: parent.height
            clip: true
            color: window.spread ? theme.colors.sidebar : Qt.alpha(theme.colors.sidebar, 1 - theme.transparency)
            Behavior on width { NumberAnimation { duration: Motion.quick; easing.type: Easing.OutCubic } }

            Row {
                id: brand
                x: window.slim ? 15 : 18
                y: 22
                spacing: 12
                Image { width: 36; height: 36; source: app.logo; sourceSize: Qt.size(72, 72) }
                Column {
                    visible: !window.slim
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Text { width: Math.min(implicitWidth, seek.visible ? 182 : 140); text: app.name; color: theme.colors.text; font.pixelSize: 16; font.weight: Font.Bold; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 12 }
                    ChannelPicker { id: picker; visible: window.inStore; current: channels.active; onPicked: channel => channels.choose(channel) }
                    Text { visible: !window.inStore && text !== ""; text: window.inCustomisation ? compositor.name : window.inGaming ? Tr.t("gamingSubtitle") : Tr.t("centerSubtitle"); color: theme.quiet; font.pixelSize: 12 }
                }
            }
            // DMS or Noctalia, only with NihilityOS. The other one needs a new system, so it asks first.
            Segments {
                id: shells
                anchors { left: parent.left; right: parent.right; top: brand.bottom; topMargin: 16; leftMargin: 12; rightMargin: 12 }
                visible: window.inCustomisation && store.shell !== "" && !window.slim
                height: visible ? implicitHeight : 0
                wide: true
                enabled: store.state === "idle"
                name: Tr.t("shellSwitch")
                values: ["dms", "noctalia"]
                current: store.shell
                label: value => value === "dms" ? "DMS" : "Noctalia"
                onPicked: value => saveFirst.ask(() => store.changeShell(value), { title: Tr.t("shellSure").arg(label(value)), text: Tr.t("shellSureText-" + value) })
            }
            Field {
                id: seek
                anchors { left: parent.left; right: parent.right; top: shells.visible ? shells.bottom : brand.bottom; topMargin: visible ? 16 : 0; leftMargin: 12; rightMargin: 20 + opener.width }
                visible: window.inCustomisation && compositor.available && !window.slim
                height: visible ? implicitHeight : 0
                finder: !["shortcuts", "matugen"].includes(window.page) || text !== "" // these two have their own search
                placeholderText: Tr.t("seek")
                onAccepted: window.spread = false // the results are under the menu
                Accessible.name: placeholderText
            }
            // Folds the menu to its drawings, or opens it again. In a small window it opens over the page.
            AbstractButton {
                id: opener
                readonly property string label: Tr.t(window.slim ? "menuOpen" : "menuFold")
                x: window.slim ? 12 : sidebar.width - width - 12
                y: window.slim ? brand.y + brand.height + 14 : seek.visible ? seek.y + (seek.height - height) / 2 : picker.visible ? brand.y + brand.height - (picker.height + height) / 2 : brand.y + (brand.height - height) / 2
                width: window.slim ? 42 : 36
                height: window.slim ? 36 : seek.visible ? seek.height : 30
                Accessible.name: label
                onClicked: if (window.narrow || window.spread) window.spread = !window.spread; else theme.menuFolded = !theme.menuFolded
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                Hint { shown: opener.hovered; x: opener.width + 8; y: 2; text: opener.label }
                background: Rectangle { radius: 11; color: window.slim ? (opener.hovered ? theme.colors.surface : "transparent") : opener.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt; border.width: opener.visualFocus ? 2 : 0; border.color: theme.colors.accent; Ripple { control: opener; radius: parent.radius } }
                contentItem: Item { Icon { anchors.centerIn: parent; name: window.slim ? "menu" : "back"; color: theme.quiet } }
            }
            Flickable {
                id: roll
                // The page on screen stays in sight in a small window.
                function show(entry) {
                    const top = entry.mapToItem(menu, 0, 0).y;
                    contentY = Math.max(0, Math.min(Math.max(contentY, top + entry.height - height), top));
                }
                anchors { left: parent.left; right: parent.right; top: window.slim ? opener.bottom : seek.bottom; bottom: gear.top; topMargin: window.slim ? 14 : 20; bottomMargin: 6; leftMargin: 12; rightMargin: 12 }
                contentHeight: menu.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: menu
                    width: parent.width
                    spacing: 14
                    Column {
                        visible: !window.inCustomisation
                        width: parent.width
                        spacing: 4
                        Repeater { model: window.inCustomisation ? [] : window.pagesHere; NavItem { required property var modelData; page: modelData[0]; symbol: modelData[1] } }
                    }
                    Section { visible: window.has("look"); name: "style"; pages: visible ? window.stylePages : [] }
                    Section { visible: window.has("look"); name: "compositor"; label: Tr.t("section-compositor").arg(compositor.name); pages: visible ? window.compositorPages : [] }
                    Section { visible: window.inStore; name: "system"; pages: window.systemPages }
                    // Always the last one.
                    Section {
                        name: "others"
                        links: app.others.filter(other => other.id !== "nihility-customisation" || compositor.available)
                    }
                }
            }
            Column {
                id: about
                opacity: window.slim ? 0 : 1
                anchors { left: parent.left; bottom: parent.bottom; margins: 18 }
                spacing: 3
                Text { visible: window.ready; text: Tr.count(catalog.count); color: theme.quiet; font.pixelSize: 12 }
                Text { text: "Version " + Qt.application.version; color: theme.quiet; font.pixelSize: 12 }
            }
            SettingsMenu { id: gear; onThemePicked: id => window.changeTheme(id); onFlatpakRemoveAsked: removeFlatpak.open(); onServiceAsked: id => window.openService(id); anchors { right: parent.right; rightMargin: window.slim ? 16 : 12; verticalCenter: about.verticalCenter } }
        }

        Item {
            id: main
            visible: !wizard.needed
            anchors { left: rail.right; right: parent.right; top: parent.top; bottom: footer.top; leftMargin: 28; rightMargin: 16; topMargin: 18; bottomMargin: 14 }

            TextField {
                id: search
                ContextMenu.menu: null
                ContextMenu.onRequested: place => EditMenu.show(search, place)
                width: Math.min(520, rebuild.x - 14)
                // The line keeps its height in Nihility Center, for the button on the right.
                height: window.light ? 0 : 42
                visible: window.inStore
                enabled: !window.held
                leftPadding: 44
                rightPadding: 40
                focus: window.inStore
                placeholderText: Tr.t("search")
                Accessible.name: placeholderText
                placeholderTextColor: theme.colors.textMuted
                color: theme.colors.text
                selectionColor: theme.colors.accent
                selectedTextColor: theme.colors.onAccent
                font.pixelSize: 14
                onTextChanged: window.opened = ""
                background: Rectangle {
                    radius: height / 2
                    color: theme.card
                    border.width: 1
                    border.color: search.activeFocus ? theme.colors.accent : theme.colors.border
                    Behavior on border.color { ColorAnimation { duration: Motion.quick } }
                    Icon { x: 15; anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18; name: "search"; color: theme.colors.textMuted }
                }
                AbstractButton {
                    visible: search.text !== ""
                    anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    width: 28
                    height: 28
                    onClicked: search.clear()
                    contentItem: Icon { name: "close"; width: 16; height: 16; color: theme.colors.textMuted }
                }
            }

            // The changes that wait go in too, with the usual question about a backup.
            PushButton {
                id: rebuild
                readonly property bool small: main.width < 620
                anchors { right: parent.right; rightMargin: 12; verticalCenter: search.verticalCenter }
                visible: !window.light
                kind: "soft"
                implicitHeight: 42
                enabled: store.configured && store.state === "idle"
                text: Tr.t("rebuild")
                Accessible.name: text
                onClicked: store.pendingCount > 0 ? saveFirst.apply() : store.rebuild()
                contentItem: Row {
                    spacing: 10
                    Icon { anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18; name: "build"; color: rebuild.ink }
                    Text { visible: !rebuild.small; anchors.verticalCenter: parent.verticalCenter; text: rebuild.text; font: rebuild.font; color: rebuild.ink }
                }
                Hint { shown: rebuild.small && rebuild.hovered; text: rebuild.text }
            }

            Rectangle {
                id: notice
                readonly property string message: !store.configured ? Tr.t("notConfigured") : catalog.error ? Tr.t("error-" + catalog.error) : ""
                visible: message !== "" && !missing.visible
                anchors { top: search.bottom; topMargin: visible ? 14 : 0; left: parent.left; right: parent.right; rightMargin: 12 }
                height: visible ? 40 : 0
                radius: 12
                color: theme.colors.warningSoft
                readonly property bool again: store.configured && ["nixpkgs", "flathub"].includes(catalog.error)
                PushButton { id: retry; visible: notice.again; anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter } kind: "soft"; implicitHeight: 30; font.pixelSize: 12; text: Tr.t("tryAgain"); onClicked: catalog.load() }
                Text { anchors { fill: parent; leftMargin: 16; rightMargin: retry.visible ? retry.width + 20 : 16 } text: notice.message; color: theme.colors.warning; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
            }

            Item {
                id: body
                anchors { top: notice.bottom; topMargin: window.light ? 0 : 20; left: parent.left; right: parent.right; bottom: parent.bottom }

                Loader {
                    id: pages
                    width: parent.width
                    height: parent.height
                    // Built a little at each frame, so the click stays smooth.
                    asynchronous: true
                    onLoaded: arrival.restart()
                    onVisibleChanged: if (visible && status === Loader.Ready) comeBack.restart()
                    Entrance { id: arrival; page: pages; dy: 12 }
                    Entrance { id: comeBack; page: pages; dx: -18 }
                    visible: window.opened === ""
                    // Going back must work when the configuration cannot be read anymore.
                    active: window.page !== "" && (!window.inStore || window.ready || (["services", "desktops"].concat(catalog.error ? ["installed", "flakes", "appimages"] : []).includes(window.page) && window.query === ""))
                    sourceComponent: window.query !== "" ? results : window.page === "discover" ? discover : window.page === "browse" ? browse : window.page === "overview" ? overview : window.page === "appimages" ? appImages : window.page === "flakes" ? flakesPage : window.page === "updates" ? updatesPage : window.page === "backup" ? backupPage : window.page === "storage" ? storagePage : window.page === "files" ? filesPage : window.page === "defaults" ? defaultsPage : window.page === "services" ? servicesPage : window.page === "desktops" ? desktopsPage : window.page === "screens" ? screensPage : window.tuned.includes(window.page) ? tuningPage : window.page === "rules" ? rulesPage : window.page === "motion" ? motionPage : window.page === "iconset" ? foldersPage : window.page === "looks" ? looksPage : window.page === "matugen" ? matugenPage : window.page === "protons" ? protonsPage : window.page === "presets" ? presetsPage : window.page === "games" ? gamesPage : window.page === "variables" ? variablesPage : window.page === "shaders" ? shadersPage : window.page === "recap" ? recapPage : window.page === "startup" ? startupPage : window.page === "shortcuts" ? shortcutsPage : installed
                }
                Details {
                    id: details
                    width: parent.width
                    height: parent.height
                    onVisibleChanged: if (visible) forward.restart()
                    Entrance { id: forward; page: details; dx: 18 }
                    visible: window.opened !== ""
                    appKey: window.opened
                    onClosed: window.opened = ""
                    onOpened: key => window.opened = key
                    onServiceAsked: id => window.openService(id)
                }
                Message {
                    id: missing
                    visible: !pages.active && window.page !== ""
                    title: Tr.t(catalog.error ? "error-" + catalog.error : "loading")
                    text: !catalog.error ? Tr.t("loadingFirst") : notice.again ? Tr.t("errorAgain") : ""
                    PushButton { visible: notice.again; anchors.horizontalCenter: parent.horizontalCenter; text: Tr.t("tryAgain"); onClicked: catalog.load() }
                }
                Message { visible: window.page === ""; icon: "screens"; title: Tr.t("noCompositor"); text: Tr.t("noCompositorText") }
            }
        }

        Component { id: discover; Discover { onServiceAsked: id => window.openService(id); onOpened: key => window.opened = key; onBrowse: window.go("browse") } }
        Component { id: browse; Browse { onOpened: key => window.opened = key } }
        Component { id: overview; Overview { onPageAsked: page => window.go(page) } }
        Component { id: appImages; AppImages { } }
        Component { id: flakesPage; Flakes { asked: window.wantedFlake; onServiceAsked: id => window.openService(id); onFlatpakRemoveAsked: removeFlatpak.open(); onApplyAsked: saveFirst.apply() } }
        Component { id: servicesPage; Services { wanted: window.wantedService; onFlatpakRemoveAsked: removeFlatpak.open() } }
        Component { id: desktopsPage; Desktops { wanted: window.wantedService } }
        Component { id: screensPage; Screens { } }
        Component { id: tuningPage; Tuning { page: window.page } }
        Component { id: foundPage; Found { wanted: window.query; pages: window.pagesHere.map(entry => entry[0]); onOpened: page => window.go(page) } }
        Component { id: rulesPage; Rules { } }
        Component { id: motionPage; Animations { } }
        Component { id: matugenPage; Matugen { } }
        Component {
            id: foldersPage
            Folders { onInstallAsked: (id, key, dark) => window.installIcons(id, key, dark) }
        }
        Component { id: looksPage; Looks { onInstallAsked: (id, key, dark) => window.installIcons(id, key, dark) } }
        Component { id: protonsPage; Protons { } }
        Component { id: presetsPage; Presets { onProtonsAsked: window.go("protons"); onGamesAsked: window.go("games") } }
        Component { id: gamesPage; Games { onProtonsAsked: window.go("protons") } }
        Component { id: variablesPage; Variables { } }
        Component { id: shadersPage; Shaders { } }
        Component { id: recapPage; Recap { } }
        Component { id: startupPage; Startup { } }
        Component { id: shortcutsPage; Shortcuts { } }
        Component { id: storagePage; Storage { onVersionsAsked: versions.open() } }
        Component { id: filesPage; Files { } }
        Component { id: defaultsPage; DefaultApps { } }
        Component { id: updatesPage; Updates { onSaveAsked: action => saveFirst.ask(action); onBackAsked: entry => window.goBack(entry); onLimitAsked: count => limit.ask(count); onVersionsAsked: versions.open() } }
        Component { id: backupPage; Backup { onSaveAsked: action => saveFirst.ask(action) } }
        Component {
            id: storeResults
            Item {
                id: answers
                readonly property var exact: window.ready ? catalog.search(window.query) : []
                readonly property bool link: flakes.address(window.query) !== ""
                function openLink() { const link = window.query; window.go("flakes"); window.wantedFlake = link; }
                // Enter in the search: the first one.
                Connections {
                    target: search
                    function onAccepted() {
                        if (answers.link)
                            answers.openLink();
                        else if (grid.count > 0)
                            window.opened = grid.apps[0].key;
                    }
                }
                // Nothing with this name: a typing mistake, maybe.
                readonly property var near: window.ready && exact.length === 0 && !link ? catalog.near(window.query) : []
                Column {
                    id: hints
                    width: parent.width - 12
                    spacing: 10
                    bottomPadding: found.count > 0 || answers.link || answers.near.length > 0 ? 14 : 0
                    Repeater { id: found; model: window.servicesFor(window.query); ServiceHint { required property var modelData; width: hints.width; service: modelData.id; onAsked: id => window.openService(id) } }
                    Note { visible: answers.link; good: true; title: Tr.t("linkFlake"); text: Tr.t("linkFlakeText"); PushButton { text: Tr.t("linkFlakeOpen"); onClicked: answers.openLink() } }
                    Text { visible: answers.near.length > 0; width: parent.width; bottomPadding: 4; text: Tr.t("nearly").arg(window.query); color: theme.quiet; font.pixelSize: 15; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                }
                AppGrid { id: grid; anchors { top: hints.bottom; left: parent.left; right: parent.right; bottom: parent.bottom } apps: answers.exact.length > 0 ? answers.exact : answers.near; onOpened: key => window.opened = key }
                Message { visible: grid.count === 0 && found.count === 0 && !answers.link; icon: "search"; title: Tr.t("nothing"); text: store.flathubProblem ? Tr.t("flathubHidden") + "\n" + Tr.t(store.flathubProblem) : Tr.t("nothingText") }
            }
        }
        Component { id: installed; Installed { onOpened: key => window.opened = key; onBrowse: window.go("discover") } }

        Rectangle {
            id: footer
            anchors { left: rail.right; right: parent.right; bottom: parent.bottom }
            height: store.pendingCount > 0 ? 66 : 0
            visible: height > 0
            clip: true
            color: theme.card
            Behavior on height { NumberAnimation { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } }

            Text {
                anchors { left: parent.left; leftMargin: 28; right: actions.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                // Reads the names again when the catalogue is ready.
                readonly property var names: { catalog.count; return store.pending.map(change => (change.changed ? "✎ " : change.adding ? "+ " : "− ") + (change.key.startsWith("service:") ? Tr.t("sv-" + change.key.slice(8)) : change.key.startsWith("channel:") ? Tr.t("channelNew").arg(change.key === "channel:stable" ? channels.number : "unstable") : change.key.startsWith("flake:") ? change.key.replace(/^.*\/([^\/]+)\/[0-9a-f]+(\?dir=[^#]+)?#((nixosModules|homeModules|homeManagerModules)\.)?/, "$1 · ").replace(" · default", "") : catalog.app(change.key).name)); }
                text: Tr.changes(store.pendingCount) + "  ·  " + names.join("   ")
                color: theme.colors.text
                font.pixelSize: 14
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            Row {
                id: actions
                anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: store.clearPending() }
                PushButton { text: Tr.t("apply"); onClicked: saveFirst.apply() }
            }
        }

        Loader { anchors.fill: parent; active: wizard.needed; source: active ? "Welcome.qml" : "" }
        SaveFirst { id: saveFirst }
        RemoveFlatpak { id: removeFlatpak }
        Versions { id: versions; onBackAsked: entry => window.goBack(entry); onLimitAsked: count => limit.ask(count) }
        VersionLimitSheet { id: limit }
    }
    // Not in the scene: it shows the scene blurred.
    Progress { anchors.fill: parent; z: 10 }

    // A picture of the old colors fades out over the new ones.
    Image {
        id: oldTheme
        property var grab: null
        anchors.fill: parent
        z: 20
        visible: opacity > 0
        opacity: 0
        OpacityAnimator {
            id: blend
            target: oldTheme
            from: 1
            to: 0
            duration: Motion.slow
            easing.type: Easing.InOutQuad
            onFinished: {
                oldTheme.source = "";
                oldTheme.grab = null;
            }
        }
    }
}
