import QtQuick
import QtQuick.Controls.Basic

// The options of a flake as a list to tick, read from its module. Only what is changed is written.
Popup {
    id: root

    property string key
    property string name
    property bool module
    property bool known // already trusted: installed, or a new version of an installed one
    property string state: "ready" // reading, ready or failed
    property var options: []
    property int byHand: 0
    property var values: ({}) // only the changed ones, by id
    property var gates: ({}) // the "enable" options that hide others
    property var rows: []
    readonly property bool risky: module ? !known : values["udev"] === true && !known
    signal accepted(string key, var settings)

    function open_(key, name, saved, known, services) {
        root.key = key;
        root.name = name;
        root.module = /#(nixosModules|homeModules|homeManagerModules)\./.test(key);
        root.known = known;
        root.saved = saved;
        root.values = {};
        root.options = [];
        root.rows = [];
        filter.text = "";
        changedOnly.checked = false;
        trust.checked = false;
        open();
        if (module) {
            state = "reading";
            flakes.readSettings(key, store.flake);
        } else {
            load([{ path: ["udev"], type: "bool", "default": false, title: Tr.t("setUdev"), description: Tr.t("setUdevText"), order: "" }]
                .concat(services.map(one => ({ path: ["start", one.name], type: "bool", "default": false, title: Tr.t("setStart").arg(one.name.replace(/\.service$/, "")), description: one.text, section: "" }))));
        }
    }
    property var saved: []
    onClosed: flakes.cancelSettings()
    Connections {
        target: flakes
        function onSettingsRead(key, options, worked) {
            if (!root.visible || key !== root.key)
                return;
            if (worked)
                root.load(options);
            else
                root.state = "failed";
        }
    }

    // ---- Options ---- //
    function id(path) { return path.join("\n"); }
    function nice(name) {
        const words = name.replace(/([a-z0-9])([A-Z])/g, "$1 $2").replace(/[-_]+/g, " ");
        return words.charAt(0).toUpperCase() + words.slice(1);
    }
    function load(read) {
        const all = read.concat([{ path: ["follow"], type: "bool", "default": false, title: Tr.t("setFollow"), description: Tr.t("setFollowText"), section: "", level: 0, gate: "", order: "\uffff" }]);
        const byId = {};
        all.forEach(one => byId[id(one.path)] = one);
        const list = all.filter(one => one.type !== "other");
        const enables = list.filter(one => one.path[one.path.length - 1] === "enable");
        const shortest = Math.min(...enables.map(one => one.path.length));
        const mains = enables.filter(one => one.path.length === shortest);
        const top = mains.length === 1 ? shortest - 1 : 0;

        // Each option depends on the nearest "enable" above it, and is shown under it.
        const enableOf = {};
        enables.forEach(one => enableOf[id(one.path.slice(0, -1))] = one);
        const place = one => {
            if (one.id !== undefined)
                return;
            const enable = one.path[one.path.length - 1] === "enable";
            const box = one.path.slice(0, enable ? -2 : -1);
            let gate = null;
            for (let i = box.length; i > 0 && !gate; --i)
                gate = enableOf[id(box.slice(0, i))] ?? null;
            if (gate)
                place(gate);
            const nested = gate && !mains.includes(gate);
            one.id = id(one.path);
            one.gate = gate ? gate.id : "";
            one.level = nested ? gate.level + 1 : 0;
            one.section = one.section ?? (nested ? gate.section : mains.includes(one) && top ? "" : box.slice(top).map(nice).join("  ›  "));
            const from = nested ? gate.path.length - 1 : box.length;
            one.title = one.title ?? one.path.slice(from, enable ? -1 : undefined).map(nice).join("  ›  ");
            one.about = (one.description ?? "").replace(/\{[a-z]+\}`/g, "`").replace(/`/g, "").replace(/\s+/g, " ").replace(/^Whether to enable /, "").trim();
            one.about = one.about.charAt(0).toUpperCase() + one.about.slice(1);
            if (one.about.replace(/\.$/, "").toLowerCase() === one.title.toLowerCase())
                one.about = "";
            one.search = (one.path.join(" ") + " " + one.title + " " + one.about).toLowerCase();
            one.order = one.order ?? one.path.map(name => name === "enable" ? "" : name.toLowerCase()).join("\n");
        };
        list.forEach(place);

        // The long lists, like hundreds of plugins, come last.
        const count = {};
        list.forEach(one => count[one.section] = (count[one.section] ?? 0) + (one.level === 0 ? 1 : 0));
        const rank = one => one.section === "" ? 0 : count[one.section] > 40 ? 2 : 1;
        list.sort((a, b) => rank(a) - rank(b) || (a.section < b.section ? -1 : a.section > b.section ? 1 : a.order < b.order ? -1 : a.order > b.order ? 1 : 0));

        const parents = {};
        list.forEach(one => { if (one.gate) parents[one.gate] = true; });
        const start = {};
        if (module && !known && saved.length === 0)
            mains.forEach(one => start[one.id] = true);
        saved.forEach(one => { if (byId[id(one.path)] !== undefined) start[id(one.path)] = one.value; });
        // The ones that this window cannot show stay as they were written.
        gates = parents;
        values = start;
        byHand = all.length - list.length;
        options = list;
        state = "ready";
        rebuild();
    }
    function value(one) { return values[one.id] ?? one["default"]; }
    function set(one, value) {
        const next = Object.assign({}, values);
        if (value === undefined || value === one["default"])
            delete next[one.id];
        else
            next[one.id] = value;
        values = next;
        if (gates[one.id])
            rebuild();
    }
    function rebuild() {
        const words = filter.text.toLowerCase().split(/\s+/).filter(word => word);
        const open = { "": true };
        // An "enable" always comes before what it hides.
        options.forEach(one => { if (gates[one.id]) open[one.id] = open[one.gate] === true && value(one) === true; });
        const top = list.itemAt(1, list.contentY);
        const kept = top ? { id: top.modelData.id, shift: list.contentY - top.y } : null;
        const shown = options.filter(one => open[one.gate] && (!changedOnly.checked || values[one.id] !== undefined) && words.every(word => one.search.includes(word)));
        rows = shown.map((one, index) => Object.assign({}, one, { first: one.section !== "" && one.section !== shown[index - 1]?.section }));
        // The list stays where it was when settings appear under a box.
        const index = kept ? rows.findIndex(one => one.id === kept.id) : -1;
        if (index > 0) {
            list.positionViewAtIndex(index, ListView.Beginning);
            list.contentY += kept.shift;
        }
    }
    function result() { return Object.keys(values).map(id => ({ path: id.split("\n"), value: values[id] })); }

    // ---- Window ---- //
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(740, (parent?.width ?? 0) - 40)
    padding: 28
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    Overlay.modal: Rectangle { color: theme.colors.scrim; Behavior on opacity { NumberAnimation { duration: Motion.quick } } }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Motion.normal; easing.type: Easing.OutQuad } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Motion.quick } }
    background: Glass { }

    contentItem: Column {
        id: content
        spacing: 14
        Text { width: parent.width; text: root.name; color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; elide: Text.ElideRight; textFormat: Text.PlainText }
        Text {
            width: parent.width
            text: Tr.t(root.state === "reading" ? "setReading" : root.state === "failed" ? "setFailed" : !root.module ? "setPackage" : "setText")
            color: root.state === "failed" ? theme.colors.danger : theme.quiet
            font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap
        }
        Item {
            visible: root.options.length > 10
            width: parent.width
            height: 40
            TextField {
                id: filter
                ContextMenu.menu: null
                ContextMenu.onRequested: place => EditMenu.show(filter, place)
                anchors { left: parent.left; right: changedOnly.left; rightMargin: 10 }
                height: 40
                leftPadding: 18
                rightPadding: 18
                placeholderText: Tr.t("setSearch").arg(root.options.length)
                Accessible.name: placeholderText
                placeholderTextColor: theme.colors.textMuted
                color: theme.colors.text
                selectionColor: theme.colors.accent
                selectedTextColor: theme.colors.onAccent
                font.pixelSize: 14
                onTextChanged: { root.rebuild(); list.positionViewAtBeginning(); }
                background: Rectangle { radius: height / 2; color: theme.card; border.width: 1; border.color: filter.activeFocus ? theme.colors.accent : theme.colors.border }
            }
            PushButton {
                id: changedOnly
                anchors.right: parent.right
                height: 40
                checkable: true
                kind: checked ? "primary" : "soft"
                text: Tr.t("setChanged") + "  " + Object.keys(root.values).length
                onCheckedChanged: { root.rebuild(); list.positionViewAtBeginning(); }
            }
        }
        ListView {
            id: list
            visible: root.state === "ready" && count > 0
            width: parent.width
            height: Math.min(contentHeight, Math.max(120, (root.parent?.height ?? 0) - 430))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.rows
            ScrollBar.vertical: ScrollBar { }
            delegate: Item {
                id: row
                required property var modelData
                readonly property bool changed: root.values[modelData.id] !== undefined
                readonly property var value: root.value(modelData)
                width: list.width - 14
                height: modelData.first ? 100 : 66
                function flip() {
                    // Without a known default, a third click gives it back.
                    if (modelData["default"] === undefined)
                        root.set(modelData, value === undefined ? true : value ? false : undefined);
                    else
                        root.set(modelData, !value);
                }
                Text {
                    visible: row.modelData.first
                    width: parent.width
                    height: 34
                    text: row.modelData.section
                    color: theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold
                    verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; textFormat: Text.PlainText
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: row.modelData.level * 22; bottomMargin: 6 }
                    height: 60
                    radius: 12
                    color: theme.card
                    border.width: 1
                    border.color: row.changed ? theme.colors.accent : theme.colors.border
                    MouseArea { anchors.fill: parent; enabled: row.modelData.type === "bool"; cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor; onClicked: row.flip() }
                    HoverHandler { id: over }
                    ToolTip {
                        visible: over.hovered && about.truncated
                        delay: 500
                        x: 14
                        y: -height - 4
                        width: Math.min(460, root.width - 60)
                        contentItem: Text { text: row.modelData.about; color: theme.colors.text; font.pixelSize: 12; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                        background: Glass { radius: 10 }
                    }
                    Column {
                        anchors { left: parent.left; leftMargin: 14; right: control.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                        spacing: 2
                        Text { width: parent.width; text: row.modelData.title; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                        Text { id: about; width: parent.width; visible: text !== ""; text: row.modelData.about; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
                    }
                    Loader {
                        id: control
                        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                        sourceComponent: row.modelData.type === "bool" ? tick : row.modelData.type === "choice" ? choice : entry
                    }
                }
                Component {
                    id: tick
                    Check {
                        checked: row.value === true
                        text: row.value === undefined ? Tr.t("setDefault") : ""
                        width: text ? implicitWidth : 24
                        Accessible.name: row.modelData.title
                        nextCheckState: () => checkState
                        onClicked: row.flip()
                    }
                }
                Component {
                    id: choice
                    ComboBox {
                        id: combo
                        readonly property bool open: row.modelData["default"] === undefined
                        readonly property var choices: (open ? [undefined] : []).concat(row.modelData.values)
                        width: 190
                        height: 36
                        model: choices.map(one => one === undefined ? Tr.t("setDefault") : String(one))
                        currentIndex: choices.indexOf(row.value)
                        onActivated: index => root.set(row.modelData, choices[index])
                        Accessible.name: row.modelData.title
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 10; color: theme.colors.window; border.width: 1; border.color: combo.visualFocus || combo.popup.visible ? theme.colors.accent : theme.colors.border }
                        contentItem: Text { leftPadding: 12; text: combo.displayText; color: theme.colors.text; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; textFormat: Text.PlainText }
                        indicator: Text { x: combo.width - width - 12; anchors.verticalCenter: parent.verticalCenter; text: "▾"; color: theme.colors.textMuted; font.pixelSize: 14 }
                        delegate: ItemDelegate {
                            id: item
                            required property string modelData
                            required property int index
                            width: combo.width - 8
                            height: 34
                            highlighted: combo.highlightedIndex === index
                            contentItem: Text { text: item.modelData; color: theme.colors.text; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; textFormat: Text.PlainText }
                            background: Rectangle { radius: 8; color: item.highlighted ? theme.colors.surface : "transparent" }
                        }
                        popup: Popup {
                            y: combo.height + 4
                            width: combo.width
                            height: Math.min(contentItem.contentHeight + 8, 250)
                            padding: 4
                            margins: 8
                            background: Glass { radius: 10 }
                            contentItem: ListView { clip: true; model: combo.popup.visible ? combo.delegateModel : null; currentIndex: combo.highlightedIndex; ScrollBar.vertical: ScrollBar { } }
                        }
                    }
                }
                Component {
                    id: entry
                    TextField {
                        id: input
                        ContextMenu.menu: null
                        ContextMenu.onRequested: place => EditMenu.show(input, place)
                        readonly property bool number: row.modelData.type === "number"
                        width: 190
                        height: 36
                        leftPadding: 12
                        rightPadding: 12
                        placeholderText: String(row.modelData["default"] ?? "") || Tr.t("setDefault")
                        placeholderTextColor: theme.colors.textMuted
                        color: theme.colors.text
                        selectionColor: theme.colors.accent
                        selectedTextColor: theme.colors.onAccent
                        font.pixelSize: 13
                        validator: number ? digits : null
                        RegularExpressionValidator { id: digits; regularExpression: /-?[0-9]{0,15}/ }
                        Component.onCompleted: text = row.changed ? String(row.value) : ""
                        onTextEdited: root.set(row.modelData, text === "" || text === "-" ? undefined : number ? Number(text) : text)
                        Accessible.name: row.modelData.title
                        background: Rectangle { radius: 10; color: theme.colors.window; border.width: 1; border.color: input.activeFocus ? theme.colors.accent : theme.colors.border }
                    }
                }
            }
        }
        Text { visible: root.state === "ready" && list.count === 0 && root.options.length > 0; text: Tr.t("setNothing"); color: theme.quiet; font.pixelSize: 14 }
        Text { visible: root.state === "ready" && root.byHand > 0; width: parent.width; text: Tr.t("setByHand").arg(root.byHand); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
        Text { visible: root.state === "ready" && root.risky; width: parent.width; text: Tr.t(root.module ? "setRisk" : "setUdevRisk"); color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Check { id: trust; visible: root.state === "ready" && root.risky; width: parent.width; text: Tr.t("setTrust") }
        Row {
            anchors.right: parent.right
            spacing: 10
            PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: root.close() }
            PushButton {
                visible: root.state === "ready"
                enabled: !root.risky || trust.checked
                text: Tr.t(store.status(root.key, "") === "" ? "install" : "setSave")
                onClicked: { root.accepted(root.key, root.result()); root.close(); }
            }
        }
    }
}
