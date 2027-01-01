import QtQuick
import QtQuick.Controls.Basic

// One shortcut: its keys, and what it does.
Sheet {
    id: sheet

    required property var told // a shortcut in words
    property string subject: "" // with a name: only the keys, and the application when it opens one
    property string family: "" // then, the only kind of application to propose
    property string old: ""
    property var held: [] // Mod, Ctrl, Alt, Shift
    property string key: ""
    property string kind: "app" // "app", "action" or "other"
    property var action: undefined
    readonly property string keys: held.concat(key ? [key] : []).join("+")
    readonly property string other: { compositor.shortcuts; return keys ? compositor.taken(keys) : ""; }
    readonly property bool clash: other !== "" && (old === "" || other !== old)
    readonly property string wanted: kind === "app" ? command.text.trim() : kind === "action" ? action?.action ?? "" : raw.text.trim()

    // The names of the keys that are not a letter or a number.
    readonly property var names: ({
        [Qt.Key_Left]: "Left", [Qt.Key_Right]: "Right", [Qt.Key_Up]: "Up", [Qt.Key_Down]: "Down", [Qt.Key_Return]: "Return", [Qt.Key_Enter]: "KP_Enter", [Qt.Key_Space]: "space", [Qt.Key_Tab]: "Tab",
        [Qt.Key_Backtab]: "Tab", [Qt.Key_Backspace]: "BackSpace", [Qt.Key_Delete]: "Delete", [Qt.Key_Insert]: "Insert", [Qt.Key_Home]: "Home", [Qt.Key_End]: "End", [Qt.Key_PageUp]: "Page_Up", [Qt.Key_PageDown]: "Page_Down",
        [Qt.Key_Print]: "Print", [Qt.Key_Pause]: "Pause", [Qt.Key_Menu]: "Menu", [Qt.Key_Ampersand]: "ampersand", [Qt.Key_Eacute]: "eacute", [Qt.Key_QuoteDbl]: "quotedbl", [Qt.Key_Apostrophe]: "apostrophe",
        [Qt.Key_ParenLeft]: "parenleft", [Qt.Key_ParenRight]: "parenright", [Qt.Key_Minus]: "minus", [Qt.Key_Egrave]: "egrave", [Qt.Key_Underscore]: "underscore", [Qt.Key_Ccedilla]: "ccedilla", [Qt.Key_Agrave]: "agrave",
        [Qt.Key_Ugrave]: "ugrave", [Qt.Key_Equal]: "equal", [Qt.Key_Comma]: "comma", [Qt.Key_Semicolon]: "semicolon", [Qt.Key_Colon]: "colon", [Qt.Key_Exclam]: "exclam", [Qt.Key_Slash]: "slash", [Qt.Key_Period]: "period",
        [Qt.Key_Less]: "less", [Qt.Key_Asterisk]: "asterisk", [Qt.Key_Dollar]: "dollar", [Qt.Key_BracketLeft]: "bracketleft", [Qt.Key_BracketRight]: "bracketright", [Qt.Key_Backslash]: "backslash", [Qt.Key_QuoteLeft]: "grave", [Qt.Key_twosuperior]: "twosuperior"
    })
    // The ones that the session may keep for itself.
    readonly property var special: ["Print", "XF86AudioRaiseVolume", "XF86AudioLowerVolume", "XF86AudioMute", "XF86AudioMicMute", "XF86AudioPlay", "XF86AudioNext", "XF86AudioPrev", "XF86MonBrightnessUp", "XF86MonBrightnessDown"]
        .concat(compositor.name === "Niri" ? ["WheelScrollUp", "WheelScrollDown"] : ["WheelUp", "WheelDown", "MouseMiddle"])

    function show(shortcut) {
        const parts = shortcut ? shortcut.keys.split("+") : ["Mod", ""];
        old = shortcut?.keys ?? "";
        key = parts.pop();
        held = parts;
        const known = shortcut ? compositor.actions.find(one => one.action === shortcut.action) : undefined;
        kind = !shortcut || shortcut.command ? "app" : known ? "action" : "other";
        action = known;
        command.text = shortcut?.command ? shortcut.action : "";
        raw.text = shortcut && !shortcut.command ? shortcut.action : "";
        open();
    }
    function hold(name) { held = held.includes(name) ? held.filter(one => one !== name) : ["Mod", "Super", "Ctrl", "Alt", "Shift"].filter(one => one === name || held.includes(one)); }
    function press(event) {
        event.accepted = true;
        if (names[event.key])
            key = names[event.key];
        else if (event.key >= Qt.Key_F1 && event.key <= Qt.Key_F24)
            key = "F" + (event.key - Qt.Key_F1 + 1);
        else if ((event.key >= Qt.Key_A && event.key <= Qt.Key_Z) || (event.key >= Qt.Key_0 && event.key <= Qt.Key_9))
            key = String.fromCharCode(event.key);
    }

    width: Math.min(600, parent.width - 60)
    contentItem: Column {
        spacing: 16
        Text { width: parent.width; text: sheet.subject || Tr.t(sheet.old ? "keyEdit" : "keyNew"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold }

        Row {
            spacing: 8
            Repeater {
                model: ["Mod", "Ctrl", "Alt", "Shift"]
                PushButton { required property string modelData; kind: sheet.held.includes(modelData) ? "primary" : "soft"; text: Tr.keys(modelData)[0]; Accessible.checked: sheet.held.includes(modelData); onClicked: sheet.hold(modelData) }
            }
            AbstractButton {
                id: catcher
                width: 200
                height: 38
                text: sheet.key ? Tr.keys(sheet.key)[0] : Tr.t("keyPress")
                property bool waiting: false // asked with a click, Enter or Space: even Tab is then a key to keep
                onClicked: { forceActiveFocus(); waiting = true; }
                onActiveFocusChanged: if (!activeFocus) waiting = false
                Keys.onPressed: event => {
                    event.accepted = false;
                    if (event.key === Qt.Key_Escape ? sheet.key === "" : waiting || ![Qt.Key_Tab, Qt.Key_Backtab, Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(event.key)) {
                        sheet.press(event);
                        waiting = waiting && [Qt.Key_Control, Qt.Key_Shift, Qt.Key_Alt, Qt.Key_Meta, Qt.Key_Super_L, Qt.Key_Super_R].includes(event.key);
                    }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle { radius: 12; color: theme.colors.surfaceAlt; border.width: catcher.activeFocus ? 2 : 0; border.color: theme.colors.accent }
                contentItem: Text { text: catcher.activeFocus && !sheet.key ? "..." : catcher.text; color: sheet.key ? theme.colors.text : theme.colors.textMuted; font.pixelSize: 14; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
            }
        }
        Text { width: parent.width; text: Tr.t("keyModText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }

        Column {
            width: parent.width
            Setting { visible: sheet.subject === ""; name: Tr.t("keySpecial"); Choice { width: 280; Accessible.name: Tr.t("keySpecial"); values: sheet.special; current: sheet.special.includes(sheet.key) ? sheet.key : undefined; label: value => value ? Tr.keys(value)[0] : Tr.t("ruleChoose"); onPicked: value => sheet.key = value } }
            Setting { visible: sheet.subject === ""; name: Tr.t("keyDoes"); Segments { name: Tr.t("keyDoes"); values: ["app", "action", "other"]; current: sheet.kind; label: value => Tr.t("keyKind-" + value); onPicked: value => sheet.kind = value } }
            Setting {
                visible: sheet.kind === "app" && (sheet.subject === "" || sheet.family !== "")
                name: Tr.t("keyApp")
                Row {
                    id: chosen
                    readonly property var app: compositor.apps.find(app => app.command === command.text)
                    spacing: 10
                    MenuIcon { visible: chosen.app !== undefined; anchors.verticalCenter: parent.verticalCenter; width: 28; height: 28; source: chosen.app?.icon ?? ""; name: chosen.app?.name ?? "" }
                    AppPicker { text: chosen.app?.name ?? Tr.t(sheet.family && command.text ? "helloUsual" : "ruleChoose"); without: app => sheet.family !== "" && app.kind !== sheet.family; onPicked: app => command.text = app.command }
                }
            }
            Setting { visible: sheet.kind === "app" && sheet.subject === ""; name: Tr.t("startCommand"); Field { id: command; width: 280; Accessible.name: Tr.t("startCommand") } }
            Setting { visible: sheet.kind === "action"; name: Tr.t("keyAction"); Choice { width: 280; Accessible.name: Tr.t("keyAction"); values: compositor.actions; current: sheet.action; label: action => action ? Tr.action(action) : Tr.t("ruleChoose"); onPicked: action => sheet.action = action } }
            Setting { visible: sheet.kind === "other"; name: Tr.t("keyRaw").arg(compositor.name); Field { id: raw; width: 280; Accessible.name: Tr.t("keyRaw").arg(compositor.name) } }
        }
        Text { visible: sheet.clash; width: parent.width; text: sheet.clash ? Tr.t("keyTaken").arg(sheet.told(compositor.shortcuts.find(one => one.keys === sheet.other))) : ""; color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap; textFormat: Text.PlainText }

        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 10
            PushButton { enabled: sheet.key !== "" && sheet.wanted !== ""; text: Tr.t(sheet.old ? "cmpSave" : "keyAdd"); onClicked: { compositor.setShortcut(sheet.old, sheet.keys, sheet.wanted, sheet.kind === "app"); sheet.close(); } }
            PushButton { visible: sheet.old !== "" && sheet.subject === ""; kind: "danger"; text: Tr.t("remove"); onClicked: { compositor.removeShortcut(sheet.old); sheet.close(); } }
            PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sheet.close() }
        }
    }
}
