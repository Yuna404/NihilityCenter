import QtQuick
import QtQuick.Controls.Basic

// The backups on the left, what the chosen one would change on the right.
Item {
    id: root

    property string chosen: ""
    readonly property var entries: backups.items
    readonly property var current: entries.find(entry => entry.path === chosen) ?? null
    readonly property var found: backups.details.path === chosen ? backups.details : null
    readonly property bool ready: found?.ready ?? false
    readonly property bool same: ready && !found.failed && found.files.length === 0
    // About the folder: a problem, or what happens to the backups of before.
    property string note: ""
    property bool wrong: false
    readonly property bool free: store.configured && store.pendingCount === 0 && !backups.saving

    signal saveAsked(var action)

    function titleOf(entry) {
        return entry.name.replace(/^before-restore/, Tr.t("backupAuto")).replace(/^\d{4}-\d\d-\d\d \d\d-\d\d-\d\d/, Tr.t("backupNoName"));
    }
    function when(date, long) {
        return date.toLocaleString(Qt.locale(), Tr.french ? (long ? "dddd d MMMM yyyy, HH:mm" : "d MMM yyyy, HH:mm") : (long ? "dddd, MMMM d yyyy, HH:mm" : "MMM d yyyy, HH:mm"));
    }
    function choose(path) {
        chosen = path;
        if (path)
            backups.inspect(path);
    }
    // Keeps the chosen one when it is still there.
    function refresh() {
        const paths = backups.items.map(entry => entry.path);
        choose(paths.includes(chosen) ? chosen : paths[0] ?? "");
    }
    function use(folder) {
        const problem = backups.use(folder);
        wrong = problem !== "";
        note = Tr.t(wrong ? problem : "backupStay");
        refresh();
    }
    Component.onCompleted: { backups.reload(); refresh(); }
    Connections { target: store; function onStateChanged() { if (store.state === "idle") { backups.reload(); root.refresh(); } } }
    Connections { target: backups; function onSaved(path) { if (path) root.choose(path); } }

    // ---- Restore ---- //
    Sheet {
        id: confirm
        onAboutToShow: agree.checked = false
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("backupRestore").arg(root.current ? root.titleOf(root.current) : ""); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.Wrap; textFormat: Text.PlainText }
            Text { width: parent.width; text: Tr.t("backupRestoreText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Text { visible: !(root.current?.center ?? true); width: parent.width; text: Tr.t("backupOld"); color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Check { id: agree; width: parent.width; text: Tr.t("backupAgree") }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: confirm.close() }
                PushButton { enabled: agree.checked; text: Tr.t("restore"); onClicked: { confirm.close(); backups.restore(root.chosen); } }
            }
        }
    }

    // ---- Delete ---- //
    Sheet {
        id: erase
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("backupDelete").arg(root.current ? root.titleOf(root.current) : ""); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.Wrap; textFormat: Text.PlainText }
            Text { width: parent.width; text: Tr.t("backupDeleteText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: erase.close() }
                PushButton { kind: "danger"; text: Tr.t("delete"); onClicked: { erase.close(); backups.remove(root.chosen); root.refresh(); } }
            }
        }
    }

    // ---- Page ---- //
    Text { id: title; text: Tr.t("backup"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }

    component Hint: ToolTip {
        id: hint
        property bool shown
        visible: shown
        delay: 700
        contentItem: Text { text: hint.text; color: theme.colors.text; font.pixelSize: 12; textFormat: Text.PlainText }
        background: Glass { radius: 8; tint: theme.colors.surfaceAlt }
    }
    component Card: Rectangle {
        radius: 16
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
    }

    Card {
        id: left
        anchors { left: parent.left; top: title.bottom; topMargin: 18; bottom: parent.bottom }
        width: Math.max(210, Math.min(320, root.width * 0.38))

        // ---- Folder ---- //
        Loader {
            id: picker
            active: false
            source: active ? "FolderPicker.qml" : ""
            onLoaded: {
                item.title = Tr.t("backupChoose");
                item.open();
            }
            Connections {
                target: picker.item
                function onPicked(folder) { picker.active = false; root.use(folder); }
                function onClosed() { picker.active = false; }
            }
        }
        Column {
            id: place
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }
            spacing: 8
            Row {
                width: parent.width
                spacing: 6
                AbstractButton {
                    id: choice
                    width: parent.width - (reset.visible ? reset.width + parent.spacing : 0)
                    height: 48
                    leftPadding: 12
                    rightPadding: 12
                    enabled: store.configured && !backups.saving
                    text: Tr.t("backupChoose")
                    Accessible.description: Tr.t("backupWhere").arg(backups.folder)
                    onClicked: picker.active = true
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle {
                        radius: 11
                        color: choice.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt
                        border.width: choice.visualFocus ? 2 : 0
                        border.color: theme.colors.accent
                        Behavior on color { ColorAnimation { duration: Motion.quick } }
                    }
                    contentItem: Item {
                        Icon { id: symbol; anchors { left: parent.left; verticalCenter: parent.verticalCenter } width: 20; height: 20; name: "folder"; color: theme.colors.accent }
                        Column {
                            anchors { left: symbol.right; leftMargin: 11; right: parent.right; verticalCenter: parent.verticalCenter }
                            spacing: 1
                            Text { width: parent.width; text: choice.text; color: theme.colors.text; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideRight }
                            Text { width: parent.width; text: backups.shown(backups.folder); color: backups.reachable ? theme.colors.textMuted : theme.colors.danger; font.pixelSize: 12; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                        }
                    }
                    Hint { shown: choice.hovered; text: backups.folder }
                }
                AbstractButton {
                    id: reset
                    visible: backups.custom
                    width: 40
                    height: 48
                    enabled: choice.enabled
                    text: Tr.t("backupReset")
                    onClicked: root.use("")
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle {
                        radius: 11
                        color: reset.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt
                        border.width: reset.visualFocus ? 2 : 0
                        border.color: theme.colors.accent
                        Behavior on color { ColorAnimation { duration: Motion.quick } }
                    }
                    contentItem: Item { Icon { anchors.centerIn: parent; width: 18; height: 18; name: "backup"; color: theme.colors.textMuted } }
                    Hint { shown: reset.hovered; text: reset.text }
                }
            }
            Text {
                readonly property bool away: !backups.reachable
                visible: text !== ""
                width: parent.width
                leftPadding: 4
                rightPadding: 4
                text: away && !root.wrong ? Tr.t("backupAway").arg(backups.shown(backups.folder)) : root.note
                color: away || root.wrong ? theme.colors.danger : theme.quiet
                font.pixelSize: 12
                lineHeight: 1.15
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
        }

        ListView {
            id: view
            anchors { left: parent.left; right: parent.right; top: place.bottom; bottom: add.top; margins: 10; topMargin: 8 }
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            model: root.entries
            delegate: AbstractButton {
                id: line
                required property var modelData
                readonly property bool active: modelData.path === root.chosen
                width: ListView.view.width
                height: 54
                text: root.titleOf(modelData)
                onClicked: root.choose(modelData.path)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 11
                    color: line.active ? Qt.tint(theme.card, theme.colors.accentSoft) : line.hovered ? theme.colors.surfaceHover : "transparent"
                    border.width: line.visualFocus ? 2 : 0
                    border.color: theme.colors.accent
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                }
                contentItem: Item {
                    // Filled and colored: nothing can delete it.
                    AbstractButton {
                        id: pin
                        readonly property bool on: line.modelData.pinned ?? false
                        anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                        width: 30
                        height: 30
                        checkable: false
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: Tr.t("savePin")
                        Accessible.checked: on
                        onClicked: backups.pin(line.modelData.path, !on)
                        Hint { shown: pin.hovered; text: Tr.t(pin.on ? "backupUnpin" : "backupPin") }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: 9
                            color: pin.on ? theme.colors.accent : pin.hovered ? theme.colors.surfaceAlt : "transparent"
                            border.width: pin.visualFocus ? 2 : pin.on ? 0 : 1
                            border.color: pin.visualFocus ? theme.colors.text : theme.colors.border
                            Behavior on color { ColorAnimation { duration: Motion.quick } }
                        }
                        contentItem: Item { Icon { anchors.centerIn: parent; width: 17; height: 17; name: "pin"; filled: pin.on; color: pin.on ? theme.colors.onAccent : theme.colors.textMuted } }
                    }
                    Column {
                        anchors { left: pin.right; right: parent.right; leftMargin: 11; rightMargin: 10; verticalCenter: parent.verticalCenter }
                        spacing: 2
                        Text { width: parent.width; text: line.text; color: theme.colors.text; font.pixelSize: 14; font.weight: line.active ? Font.DemiBold : Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                        Text { width: parent.width; text: root.when(line.modelData.date, false); color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight }
                    }
                }
            }
        }
        Text {
            visible: view.count === 0
            anchors { left: parent.left; right: parent.right; margins: 20; verticalCenter: view.verticalCenter }
            text: Tr.t("backupNone")
            color: theme.quiet
            font.pixelSize: 13
            lineHeight: 1.15
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        PushButton {
            id: add
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 }
            enabled: store.configured && !backups.saving && backups.reachable
            text: Tr.t(backups.saving ? "saving" : "backupAdd")
            onClicked: root.saveAsked(null)
        }
    }

    Card {
        id: right
        anchors { left: left.right; leftMargin: 12; right: parent.right; rightMargin: 12; top: left.top; bottom: parent.bottom }

        // A title, then the names under it.
        component Group: Column {
            id: group
            property string sign
            property string label
            property var names: []
            property color tone: theme.colors.text
            readonly property int most: 100
            visible: names.length > 0
            width: parent.width
            spacing: 5
            Text { width: parent.width; text: group.sign + "  " + group.label; color: group.tone; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Text {
                width: parent.width
                leftPadding: 20
                text: group.names.slice(0, group.most).join("\n") + (group.names.length > group.most ? "\n" + Tr.t("updatesMore").arg(group.names.length - group.most) : "")
                color: theme.colors.textMuted
                font.pixelSize: 13
                lineHeight: 1.2
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
        }

        Flickable {
            id: scroll
            visible: !!root.current
            anchors { left: parent.left; right: parent.right; top: parent.top; bottom: buttons.top; margins: 20; bottomMargin: 14 }
            contentHeight: about.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            Column {
                id: about
                width: scroll.width - 10
                spacing: 16
                Column {
                    width: parent.width
                    spacing: 4
                    Text { width: parent.width; text: root.current ? root.titleOf(root.current) : ""; color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                    Text { width: parent.width; text: root.current ? root.when(root.current.date, true) : ""; color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }
                    Text { visible: root.current?.pinned ?? false; width: parent.width; text: Tr.t("backupPinned"); color: theme.colors.accent; font.pixelSize: 13; wrapMode: Text.WordWrap }
                }
                Text { width: parent.width; text: Tr.t("backupConfigText"); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
                Text { visible: !(root.current?.center ?? true) && !(root.found?.failed ?? false); width: parent.width; text: Tr.t("backupOld"); color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
                Rectangle { width: parent.width; height: 1; color: theme.colors.border }
                Text {
                    width: parent.width
                    text: Tr.t(!root.ready ? "backupReading" : root.found?.failed ? "backupUnreadable" : root.same ? "backupSame" : "backupIf")
                    color: root.found?.failed ? theme.colors.danger : theme.colors.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
                Group { sign: "+"; label: Tr.t("backupAppsBack"); names: root.found?.adds ?? []; tone: theme.colors.second }
                Group { sign: "~"; label: Tr.t("backupAppsOther"); names: root.found?.changes ?? []; tone: theme.colors.warning }
                Group { sign: "−"; label: Tr.t("backupAppsGone"); names: root.found?.removes ?? []; tone: theme.colors.danger }
                Text { visible: root.found?.settings ?? false; width: parent.width; text: "~  " + Tr.t("historySettings"); color: theme.colors.warning; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
                Repeater {
                    model: [["add", "+", theme.colors.second], ["change", "~", theme.colors.warning], ["remove", "−", theme.colors.danger]]
                    Group {
                        required property var modelData
                        sign: modelData[1]
                        tone: modelData[2]
                        label: Tr.t("backupFiles-" + modelData[0])
                        names: (root.found?.files ?? []).filter(file => file.kind === modelData[0]).map(file => file.name === "flake.lock" ? file.name + "  ·  " + Tr.t("backupLock") : file.name)
                    }
                }
                Text { width: parent.width; text: Tr.t("backupIn").arg(backups.shown(root.chosen)); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.Wrap; textFormat: Text.PlainText }
            }
        }
        Column {
            id: buttons
            readonly property bool small: width < 280
            visible: !!root.current
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 20 }
            spacing: 10
            Text { visible: store.pendingCount > 0; width: parent.width; text: Tr.t("historyBusy"); color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
            Flow {
                width: parent.width
                spacing: buttons.small ? 8 : 10
                component Act: PushButton { implicitHeight: buttons.small ? 32 : 38; leftPadding: buttons.small ? 13 : 18; rightPadding: leftPadding; font.pixelSize: buttons.small ? 13 : 14 }
                Act {
                    enabled: root.free && root.ready && !root.same && !(root.found?.failed ?? false)
                    text: Tr.t("restore")
                    onClicked: confirm.open()
                }
                Act { kind: "soft"; text: Tr.t(buttons.small ? "backupShowShort" : "backupShow"); Accessible.name: Tr.t("backupShow"); onClicked: backups.show(root.chosen) }
                Act { enabled: !(root.current?.pinned ?? false) && !backups.saving; kind: "danger"; text: Tr.t("delete"); onClicked: erase.open() }
            }
        }
        Message { visible: !root.current; icon: "backup"; text: Tr.t("backupConfigText") }
    }
}
