import QtQuick
import QtQuick.Controls.Basic

// The window of Nihility Hello: the usual keys, then a tour where each of them is tried for real.
ApplicationWindow {
    id: window

    readonly property Item backdrop: scene // what is blurred behind the popups, see Glass.qml
    property string page: pages.includes(app.page) ? app.page : "hello"
    readonly property var pages: ["hello"].concat(compositor.available ? ["keys"] : [], tour, ["end"])
    readonly property int place: Math.max(0, pages.indexOf(page))
    readonly property bool trying: tour.includes(page)

    // ---- Keys ---- //
    // Every shortcut by what it is for: the name of an action, of a command, or the kind of the application.
    readonly property var found: {
        const all = {};
        for (const shortcut of compositor.shortcuts) {
            const id = meaning(shortcut);
            if (id)
                (all[id] = all[id] ?? []).push(shortcut);
        }
        // The easiest to remember comes first.
        const rank = keys => /^Mod\+(Left|Right|Return|space)$/i.test(keys) ? 0 : /^Mod\+[^+]+$/i.test(keys) ? 1 : 2;
        for (const id in all)
            all[id].sort((one, other) => rank(one.keys) - rank(other.keys));
        return all;
    }
    function meaning(shortcut) {
        const action = shortcut.action;
        if (!shortcut.command) {
            const known = compositor.actions.find(one => one.action === action);
            return known ? known.id + (known.number || "") : "";
        }
        const program = text => text.split(" ")[0].split("/").pop();
        return compositor.commands.find(one => action.includes(one[0]))?.[1]
            ?? compositor.apps.find(app => app.kind && (app.command === action || (!app.command.startsWith("flatpak ") && program(app.command) === program(action))))?.kind ?? "";
    }
    function keysOf(id) { return found[id]?.[0].keys ?? ""; }

    // What it is, its picture, the kind of application, and the keys to propose when it has none.
    readonly property var usual: [
        { id: "launcher", symbol: "search", kind: "", free: [] },
        { id: "terminal", symbol: "terminal", kind: "terminal", free: ["Mod+Return", "Mod+T"] },
        { id: "files", symbol: "folder", kind: "files", free: ["Mod+E"] },
        { id: "browser", symbol: "browser", kind: "browser", free: ["Mod+B", "Mod+W"] },
        { id: "tools", symbol: "grid", kind: "tools", free: ["Mod+T", "Mod+G"] },
        { id: "close", symbol: "close", kind: "", free: ["Mod+Q"] },
        { id: "maximize", symbol: "desktop", kind: "", free: ["Mod+F"] },
        { id: "shot", symbol: "image", kind: "", free: ["Print"] },
        { id: "lock", symbol: "login", kind: "", free: [] }
    ].filter(one => found[one.id] || (one.free.length > 0 && (one.kind ? compositor.apps.some(app => app.kind === one.kind) : compositor.actions.some(action => action.id === one.id))))

    // ---- Tour ---- //
    // Only the keys that exist.
    // The arrows do not go from a floating window to one that is not: Alt+Tab does.
    readonly property var focusKeys: found["switcher"] ? ["switcher"] : ["focus-left", "focus-right"]
    readonly property var tour: !compositor.ready ? [] : [["launcher", ["launcher"]], ["terminal", ["terminal"]], ["focus", focusKeys], ["close", ["close"]], ["spaces", ["space2", "space1"]], ["sheet", ["sheet"]]]
        .filter(step => step[1].every(id => found[id])).map(step => step[0])
    readonly property var toPress: ({ "focus": focusKeys, "spaces": ["space2", "space1"] })[page] ?? [page]
    property var tried: []
    readonly property bool success: tried.includes(page)
    property int open: -1 // how many windows there were when the step began
    property bool left: false
    // These steps need a second window, and the terminal was not opened.
    readonly property bool alone: (page === "focus" || page === "close") && !success && compositor.windowCount === 1 && keysOf("terminal") !== ""
    property bool caught: false // the person closed this window, in the step that teaches it

    function succeed() { if (trying && !success) tried = tried.concat([page]); }
    function go(name) {
        open = compositor.windowCount || -1;
        left = false;
        page = name;
    }
    onActiveChanged: {
        if (!active)
            left = true;
        // The launcher takes the keyboard. For the others, the person leaves this window and comes back.
        if (page === "launcher" ? !active : active && left && (page === "focus" || page === "spaces"))
            succeed();
    }
    Timer { interval: 700; repeat: true; running: window.trying; onTriggered: compositor.refreshWindows() }
    Connections {
        target: compositor
        function onWindowsChanged() { window.count(); }
    }
    function count() {
        const now = compositor.windowCount;
        if (open >= 0 && (page === "terminal" ? now > open : page === "close" && now < open))
            succeed();
        open = now;
    }

    width: Math.min(1040, Screen.desktopAvailableWidth || 1040)
    height: Math.min(740, (Screen.desktopAvailableHeight || 740) - 30) // with its buttons, on a small laptop too
    minimumWidth: 640
    minimumHeight: 520
    visible: true
    title: app.name
    color: "transparent"
    Component.onCompleted: { compositor.refresh(); compositor.refreshWindows(); }
    onClosing: close => {
        close.accepted = false;
        if (page === "close" && !success) {
            caught = true;
            succeed();
        } else
            app.closeWindow();
    }
    Connections { target: app; function onPageAsked(page) { if (window.pages.includes(page)) window.go(page); } }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; onActivated: app.quit() }

    component Title: Text { Accessible.role: Accessible.StaticText; Accessible.name: text; width: parent.width; color: theme.colors.text; font.pixelSize: 29; font.weight: Font.Bold; wrapMode: Text.WordWrap }
    component Words: Text { Accessible.role: Accessible.StaticText; Accessible.name: text; width: parent.width; color: theme.quiet; font.pixelSize: 15; lineHeight: 1.25; wrapMode: Text.WordWrap; textFormat: Text.PlainText }

    Rectangle {
        id: scene
        anchors.fill: parent
        color: Qt.alpha(theme.colors.window, 1 - theme.transparency)

        Flickable {
            id: scroll
            anchors { left: parent.left; right: parent.right; top: parent.top; bottom: bar.top }
            contentHeight: Math.max(height, content.height + 64)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }

            Loader {
                id: content
                anchors.centerIn: parent
                width: Math.min(820, scroll.width - 64)
                sourceComponent: window.page === "hello" ? welcome : window.page === "keys" ? keys : window.page === "end" ? end : step
                opacity: 1
                NumberAnimation { id: arrival; target: content; property: "opacity"; from: 0; to: 1; duration: Motion.normal; easing.type: Easing.InOutQuad }
            }
            Connections { target: window; function onPageChanged() { scroll.contentY = 0; arrival.restart(); } }
        }

        Rectangle {
            id: bar
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 66
            color: theme.card
            SettingsMenu { id: gear; x: 16; anchors.verticalCenter: parent.verticalCenter; onThemePicked: id => theme.choice = id }
            Row {
                anchors.centerIn: parent
                spacing: 7
                Repeater {
                    model: window.pages.length
                    Rectangle { required property int index; readonly property bool here: index === window.place; anchors.verticalCenter: parent.verticalCenter; width: here ? 22 : 8; height: 8; radius: 4; color: index <= window.place ? theme.colors.accent : theme.colors.border; Behavior on width { NumberAnimation { duration: Motion.normal; easing.type: Easing.OutQuad } } }
                }
            }
            Row {
                anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
                spacing: 10
                PushButton { visible: window.place > 0; kind: "soft"; text: Tr.t("helloBack"); onClicked: window.go(window.pages[window.place - 1]) }
                PushButton {
                    readonly property bool last: window.page === "end"
                    focus: true
                    text: Tr.t(last ? "helloFinish" : window.place === 0 ? "helloStart" : window.trying && !window.success ? "helloSkip" : "helloNext")
                    kind: window.trying && !window.success ? "soft" : "primary"
                    onClicked: last ? app.closeWindow() : window.go(window.pages[window.place + 1])
                    Keys.onReturnPressed: click()
                }
            }
        }
    }

    // ---- Welcome ---- //
    Component {
        id: welcome
        Column {
            spacing: 18
            Image { anchors.horizontalCenter: parent.horizontalCenter; width: 128; height: 128; source: app.logo; sourceSize: Qt.size(256, 256) }
            Title { text: Tr.t("helloTitle"); horizontalAlignment: Text.AlignHCenter; font.pixelSize: 34 }
            Words { anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(560, parent.width); text: Tr.t(compositor.available ? "helloText" : "helloTextOther"); horizontalAlignment: Text.AlignHCenter }
            Rectangle {
                visible: compositor.available
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(560, parent.width)
                height: Math.max(note.implicitHeight, 44) + 32
                radius: 16
                color: theme.card
                border.width: 1
                border.color: theme.colors.border
                KeyCaps { id: cap; x: 20; anchors.verticalCenter: parent.verticalCenter; size: 40; keys: "Mod" }
                Words { id: note; anchors { left: cap.right; leftMargin: 20; right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter } text: Tr.t("helloSuper"); font.pixelSize: 14 }
            }
        }
    }

    // ---- Keys ---- //
    Component {
        id: keys
        Column {
            spacing: 16
            Title { text: Tr.t("helloKeys") }
            Words { text: Tr.t(window.usual.some(one => !window.found[one.id]) ? "helloKeysSome" : "helloKeysText") }
            Rectangle {
                visible: compositor.problem !== ""
                width: parent.width
                height: trouble.implicitHeight + 24
                radius: 12
                color: theme.colors.warningSoft
                Text { id: trouble; anchors { left: parent.left; right: parent.right; margins: 16; verticalCenter: parent.verticalCenter } text: compositor.problem ? Tr.t("cmpProblem-" + compositor.problem).arg(compositor.name) : ""; color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
            }
            TuneCard {
                visible: compositor.ready
                Repeater {
                    model: window.usual
                    AbstractButton {
                        id: line
                        required property var modelData
                        readonly property var mine: window.found[modelData.id] ?? []
                        width: parent.width
                        height: 50
                        text: Tr.t("helloKey-" + modelData.id)
                        Accessible.name: text + ", " + (mine.length ? Tr.keys(mine[0].keys).join(" + ") : Tr.t("helloNoKey"))
                        onClicked: sheet.edit(modelData, mine[0])
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { x: -10; width: parent.width + 20; radius: 11; color: line.hovered ? theme.colors.surfaceHover : "transparent"; border.width: line.visualFocus ? 2 : 0; border.color: theme.colors.accent; Behavior on color { ColorAnimation { duration: Motion.quick } } }
                        contentItem: Item {
                            Icon { id: sign; anchors.verticalCenter: parent.verticalCenter; width: 20; height: 20; name: line.modelData.symbol; color: theme.colors.accent }
                            Text { anchors { left: sign.right; leftMargin: 14; right: caps.left; rightMargin: 12; verticalCenter: parent.verticalCenter } text: line.text; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight }
                            Row {
                                id: caps
                                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                spacing: 14
                                KeyCaps { visible: line.mine.length > 0; anchors.verticalCenter: parent.verticalCenter; size: 28; keys: line.mine[0]?.keys ?? "" }
                                Text { anchors.verticalCenter: parent.verticalCenter; text: Tr.t(line.mine.length ? "helloChange" : "helloAdd"); color: theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold }
                            }
                        }
                    }
                }
            }
            Text { visible: !compositor.ready; text: Tr.t("cmpLoading"); color: theme.quiet; font.pixelSize: 14 }
            UndoButton { of: compositor }
        }
    }

    // ---- One Step Of The Tour ---- //
    Component {
        id: step
        Column {
            spacing: 22
            HelloScene { anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(500, parent.width, scroll.height * 0.85); act: window.page }
            Title { text: Tr.t("tour-" + window.page); horizontalAlignment: Text.AlignHCenter }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 18
                Repeater {
                    model: window.toPress
                    Row {
                        required property string modelData
                        required property int index
                        spacing: 18
                        Text { visible: parent.index > 0; anchors.verticalCenter: parent.verticalCenter; text: Tr.t(window.page === "focus" ? "helloOr" : "helloThen"); color: theme.quiet; font.pixelSize: 14 }
                        KeyCaps { size: 42; keys: window.keysOf(parent.modelData) }
                    }
                }
            }
            Words { anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(600, parent.width); text: window.alone ? Tr.t("tourAlone").arg(Tr.keys(window.keysOf("terminal")).join(" + ")) : Tr.t("tourText-" + window.page); horizontalAlignment: Text.AlignHCenter }
            // It keeps its place, so that nothing jumps.
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                opacity: window.success ? 1 : 0
                spacing: 10
                Behavior on opacity { NumberAnimation { duration: Motion.normal } }
                Icon { anchors.verticalCenter: parent.verticalCenter; width: 24; height: 24; name: "check"; color: theme.colors.accent }
                Text { anchors.verticalCenter: parent.verticalCenter; text: Tr.t(window.caught && window.page === "close" ? "helloCaught" : "helloDone"); color: theme.colors.accent; font.pixelSize: 16; font.weight: Font.DemiBold; Accessible.ignored: !window.success }
            }
        }
    }

    // ---- End ---- //
    Component {
        id: end
        Column {
            spacing: 14
            Title { text: Tr.t("helloEnd") }
            Words { text: Tr.t("helloEndText"); bottomPadding: 6 }
            Repeater {
                // The small tools of NihilityOS, when they are there.
                model: app.others.filter(other => other.id !== "nihility-customisation" || compositor.available)
                    .concat(compositor.apps.filter(one => one.kind === "tools").map(one => ({ id: one.command, name: one.name, logo: "image://app/nihility-tools" })))
                AbstractButton {
                    id: card
                    required property var modelData
                    width: parent.width
                    height: 76
                    text: modelData.name
                    onClicked: app.openOther(modelData.id)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle { radius: 16; color: card.hovered ? theme.cardHover : theme.card; border.width: card.visualFocus ? 2 : 1; border.color: card.visualFocus ? theme.colors.accent : theme.colors.border; Behavior on color { ColorAnimation { duration: Motion.quick } } Ripple { control: card; radius: parent.radius } }
                    contentItem: Item {
                        Image { id: face; x: 16; anchors.verticalCenter: parent.verticalCenter; width: 48; height: 48; source: card.modelData.logo; sourceSize: Qt.size(96, 96) }
                        Column {
                            anchors { left: face.right; leftMargin: 16; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                            spacing: 4
                            Text { width: parent.width; text: card.text; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                            Text { width: parent.width; text: Tr.t("helloFor-" + card.modelData.id); color: theme.colors.textMuted; font.pixelSize: 13; elide: Text.ElideRight }
                        }
                    }
                }
            }
        }
    }

    ShortcutSheet {
        id: sheet
        told: shortcut => {
            const id = window.meaning(shortcut);
            const action = compositor.actions.find(one => one.action === shortcut.action);
            return action ? Tr.action(action) : Tr.words["helloKey-" + id] ? Tr.t("helloKey-" + id) : Tr.words["cmd-" + id] ? Tr.t("cmd-" + id) : shortcut.action;
        }
        function edit(line, shortcut) {
            subject = Tr.t("helloKey-" + line.id);
            family = line.kind;
            const keys = line.free.find(one => !compositor.taken(one)) ?? "";
            const app = line.kind ? compositor.apps.find(app => app.kind === line.kind) : undefined;
            show(shortcut ?? { keys: keys || "Mod+", action: app?.command ?? compositor.actions.find(one => one.id === line.id)?.action ?? "", command: app !== undefined });
            // The keys are new: there is nothing to replace.
            if (!shortcut)
                old = "";
        }
    }
}
