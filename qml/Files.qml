import QtQuick
import QtQuick.Controls.Basic

// Yesterday's files: what was deleted or changed on the left, how it was before on the right.
Item {
    id: root

    property bool gone: true
    property string chosen: ""
    property double version: 0
    property string note: ""
    property bool wrong: false
    property var asked: null // what the window of confirmation is about: title, text, action
    readonly property var entries: { keeper.busy; keeper.summary; return keeper.on ? keeper.find(search.text, gone) : []; }
    readonly property var current: entries.find(entry => entry.path === chosen) ?? null
    readonly property var versions: { keeper.busy; return current && !current.whole ? keeper.versions(chosen) : []; }
    readonly property var older: versions.filter(entry => !entry.current)
    readonly property var picked: older.find(entry => entry.id === version) ?? older[0] ?? null
    readonly property var look: picked ? keeper.preview(chosen, picked.id) : ({})
    readonly property var summary: keeper.summary

    function when(date) {
        const day = new Date(date.getFullYear(), date.getMonth(), date.getDate());
        const today = new Date();
        const days = Math.round((new Date(today.getFullYear(), today.getMonth(), today.getDate()) - day) / 86400000);
        const hour = date.toLocaleString(Qt.locale(), "HH:mm");
        if (days === 0)
            return (Tr.french ? "aujourd'hui, " : "today, ") + hour;
        if (days === 1)
            return (Tr.french ? "hier, " : "yesterday, ") + hour;
        return date.toLocaleString(Qt.locale(), (Tr.french ? "d MMMM" : "MMMM d") + (date.getFullYear() === today.getFullYear() ? "" : " yyyy") + ", HH:mm");
    }
    function symbolOf(entry) {
        const end = entry.name.split(".").pop().toLowerCase();
        return entry.whole ? "folder" : /^(png|jpe?g|webp|gif|bmp|svg|heic|avif|kra|xcf|psd)$/.test(end) ? "image" : /^(mp4|mkv|webm|mov|avi)$/.test(end) ? "video" : /^(mp3|flac|ogg|wav|opus|m4a)$/.test(end) ? "music" : "document";
    }
    function ask(title, text, button, action) {
        asked = { title: title, text: text, button: button, action: action };
        sure.open();
    }
    function say(text, bad) { note = text; wrong = bad; }

    Component.onCompleted: keeper.refresh()
    onGoneChanged: { chosen = ""; note = ""; }
    onChosenChanged: version = 0
    Connections {
        target: keeper
        function onRestored(path, problem) { root.say(problem ? Tr.t("filesProblem-" + problem) : Tr.t("filesBack").arg(path.split("/").pop()) + (root.gone ? "" : " " + Tr.t("filesBackText")), problem !== ""); }
    }

    // ---- Windows ---- //
    Sheet {
        id: sure
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: root.asked?.title ?? ""; color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.Wrap; textFormat: Text.PlainText }
            Text { width: parent.width; text: root.asked?.text ?? ""; color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sure.close() }
                PushButton { kind: "danger"; text: root.asked?.button ?? ""; onClicked: { sure.close(); root.asked.action(); } }
            }
        }
    }
    Sheet {
        id: choices
        property string problem: ""
        onAboutToShow: problem = ""
        contentItem: Column {
            spacing: 12
            Text { text: Tr.t("filesFolders"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold }
            Text { width: parent.width; text: Tr.t("filesFoldersText"); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Repeater {
                model: keeper.folders
                Rectangle {
                    id: line
                    required property var modelData
                    width: parent.width
                    height: 52
                    radius: 12
                    color: theme.colors.surfaceAlt
                    Icon { id: sign; x: 14; anchors.verticalCenter: parent.verticalCenter; name: "folder"; color: theme.colors.accent }
                    Column {
                        anchors { left: sign.right; leftMargin: 12; right: away.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                        Text { width: parent.width; text: line.modelData.home; color: theme.colors.text; font.pixelSize: 14; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                        Text { visible: line.modelData.state !== ""; width: parent.width; text: Tr.t("filesRefused"); color: theme.colors.warning; font.pixelSize: 12; elide: Text.ElideRight }
                    }
                    PushButton {
                        id: away
                        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        kind: "soft"
                        enabled: !keeper.busy
                        text: Tr.t("remove")
                        onClicked: root.ask(Tr.t("filesRemoveSure").arg(line.modelData.name), Tr.t("filesForgetText"), Tr.t("remove"), () => keeper.removeFolder(line.modelData.path))
                    }
                }
            }
            Text { visible: choices.problem !== ""; width: parent.width; text: choices.problem ? Tr.t("filesProblem-" + choices.problem) : ""; color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
            Flow {
                width: parent.width
                spacing: 10
                PushButton { enabled: !keeper.busy; text: Tr.t("filesAdd"); onClicked: picker.active = true }
                PushButton { kind: "soft"; text: Tr.t("filesStop"); onClicked: { keeper.setOn(false); choices.close(); } }
                PushButton { kind: "soft"; enabled: !keeper.busy; text: Tr.t("filesForgetAll"); onClicked: root.ask(Tr.t("filesForgetAll") + (Tr.french ? " ?" : "?"), Tr.t("filesForgetAllText"), Tr.t("delete"), () => keeper.forgetAll()) }
            }
        }
    }
    Loader {
        id: picker
        active: false
        source: active ? "FolderPicker.qml" : ""
        onLoaded: item.open()
        Connections {
            target: picker.item
            function onPicked(folder) { picker.active = false; choices.problem = keeper.addFolder(folder); }
            function onClosed() { picker.active = false; }
        }
    }

    // ---- Page ---- //
    Text { id: title; text: Tr.t("files"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
    // What just happened takes its place, so that nothing moves under the pointer.
    Text { id: subtitle; readonly property string shown: !keeper.on ? "" : root.note || (root.summary.full ? Tr.t("filesFull") : ""); anchors { top: title.bottom; topMargin: 6; left: parent.left; right: parent.right } text: shown || Tr.t("filesText"); color: !shown ? theme.quiet : root.wrong || !root.note ? theme.colors.warning : theme.colors.text; font.pixelSize: 14; elide: Text.ElideRight; textFormat: Text.PlainText }
    PushButton { visible: keeper.on; anchors { right: parent.right; verticalCenter: title.verticalCenter } kind: "soft"; text: Tr.t("filesFolders"); onClicked: choices.open() }

    component Card: Rectangle {
        radius: 16
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
    }

    // ---- Before The Choice ---- //
    Card {
        visible: !keeper.on
        anchors { top: subtitle.bottom; topMargin: 18; left: parent.left; right: parent.right }
        height: intro.implicitHeight + 52
        Column {
            id: intro
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 28 }
            spacing: 16
            // Three sheets of paper, the oldest behind.
            Item {
                width: 130
                height: 84
                Repeater {
                    model: 3
                    Rectangle {
                        required property int index
                        x: 2 + index * 24
                        y: 16 - index * 7
                        width: 54
                        height: 66
                        radius: 9
                        color: Qt.tint(theme.colors.surface, theme.colors.accentSoft)
                        border.width: 2
                        border.color: Qt.tint(theme.colors.surface, Qt.alpha(theme.colors.accent, 0.35 + index * 0.325))
                        Column {
                            x: 11
                            y: 15
                            spacing: 7
                            Repeater { model: parent.parent.index + 1; Rectangle { required property int index; width: 30 - index * 6; height: 4; radius: 2; color: theme.colors.accent } }
                        }
                    }
                }
            }
            Text { width: parent.width; text: Tr.t("filesIntro"); color: theme.colors.text; font.pixelSize: 21; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: Math.min(parent.width, 680); text: Tr.t("filesIntroText"); color: theme.colors.text; font.pixelSize: 15; lineHeight: 1.2; wrapMode: Text.WordWrap }
            Column {
                width: Math.min(parent.width, 680)
                spacing: 7
                Repeater {
                    model: ["filesIntroPlace", "filesIntroSecret", "filesIntroLimit"]
                    Row {
                        required property string modelData
                        width: parent.width
                        spacing: 10
                        Rectangle { y: 7; width: 5; height: 5; radius: 3; color: theme.colors.accent }
                        Text { width: parent.width - 15; text: Tr.t(parent.modelData); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
                    }
                }
            }
            Text { visible: !keeper.possible; width: parent.width; text: Tr.t("filesImpossible"); color: theme.colors.warning; font.pixelSize: 14; wrapMode: Text.WordWrap }
            PushButton { visible: keeper.possible; enabled: !keeper.busy; text: Tr.t("filesStart"); onClicked: keeper.setOn(true) }
        }
    }

    // ---- The Files ---- //
    Card {
        id: left
        visible: keeper.on
        anchors { left: parent.left; top: subtitle.bottom; topMargin: 18; bottom: status.top; bottomMargin: 10 }
        width: Math.max(185, Math.min(380, root.width * 0.42))
        Segments {
            id: kinds
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
            wide: true
            name: Tr.t("files")
            values: [true, false]
            current: root.gone
            label: value => Tr.t(value ? "filesGone" : "filesChanged")
            onPicked: value => root.gone = value
        }
        Field { id: search; anchors { left: parent.left; right: parent.right; top: kinds.bottom; margins: 12; topMargin: 10 } implicitHeight: 40; placeholderText: Tr.t("filesSearch"); Accessible.name: placeholderText; Keys.onEscapePressed: clear() }
        ListView {
            id: list
            anchors { left: parent.left; right: parent.right; top: search.bottom; bottom: parent.bottom; margins: 8; topMargin: 8 }
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            model: root.entries
            ScrollBar.vertical: ScrollBar { }
            delegate: AbstractButton {
                id: row
                required property var modelData
                readonly property bool active: root.chosen === modelData.path
                width: list.width
                height: 54
                text: modelData.name
                Accessible.description: modelData.folder
                onClicked: { root.note = ""; root.chosen = modelData.path; }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 11
                    color: row.active ? theme.colors.accentSoft : row.hovered ? theme.colors.surfaceHover : "transparent"
                    border.width: row.visualFocus ? 2 : 0
                    border.color: theme.colors.accent
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                }
                contentItem: Item {
                    Icon { id: kind; x: 10; anchors.verticalCenter: parent.verticalCenter; name: root.symbolOf(row.modelData); color: row.active ? theme.colors.accent : theme.quiet }
                    Column {
                        anchors { left: kind.right; leftMargin: 12; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                        spacing: 2
                        Text { width: parent.width; text: row.text; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                        Text { width: parent.width; text: root.when(row.modelData.date) + "  ·  " + row.modelData.folder; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
                    }
                }
            }
            Text {
                visible: list.count === 0
                anchors.centerIn: parent
                width: parent.width - 30
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: Tr.t(keeper.busy ? "filesLooking" : search.text.trim() ? "filesNoneFound" : root.gone ? "filesNoneGone" : "filesNoneChanged")
                color: theme.quiet
                font.pixelSize: 14
            }
        }
    }
    Card {
        id: right
        visible: keeper.on
        anchors { left: left.right; leftMargin: 14; right: parent.right; top: left.top; bottom: left.bottom }
        Text { visible: !root.current; anchors.centerIn: parent; width: parent.width - 60; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; text: Tr.t("filesPick"); color: theme.quiet; font.pixelSize: 14 }
        Column {
            id: head
            visible: root.current !== null
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            spacing: 4
            Text { width: parent.width; text: root.current?.name ?? ""; color: theme.colors.text; font.pixelSize: 19; font.weight: Font.Bold; elide: Text.ElideMiddle; textFormat: Text.PlainText }
            Text { width: parent.width; text: !root.current ? "" : root.current.whole ? (root.current.count > 1 ? Tr.t("filesFolder").arg(root.current.count) : Tr.t("filesFolderOne")) : "~/" + root.current.folder; color: theme.colors.textMuted; font.pixelSize: 13; elide: Text.ElideMiddle; textFormat: Text.PlainText }
        }
        // One line for each version, then what it looks like.
        ListView {
            id: times
            visible: root.current !== null && !root.current.whole
            anchors { left: parent.left; right: parent.right; top: head.bottom; margins: 12; topMargin: 14 }
            height: Math.min(contentHeight, Math.max(44, right.height * 0.34))
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            model: root.versions
            ScrollBar.vertical: ScrollBar { policy: times.contentHeight > times.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
            delegate: AbstractButton {
                id: time
                required property var modelData
                required property int index
                readonly property bool active: root.picked?.id === modelData.id
                width: times.width
                height: 42
                enabled: !modelData.current
                text: (root.width < 640 ? "" : Tr.t("filesVersion") + " ") + root.when(modelData.date)
                onClicked: root.version = modelData.id
                HoverHandler { enabled: time.enabled; cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 10
                    color: time.active ? theme.colors.accentSoft : time.hovered && time.enabled ? theme.colors.surfaceHover : "transparent"
                    border.width: time.visualFocus ? 2 : 0
                    border.color: theme.colors.accent
                }
                contentItem: Item {
                    Rectangle { id: dot; x: 12; anchors.verticalCenter: parent.verticalCenter; width: 10; height: 10; radius: 5; color: time.active ? theme.colors.accent : "transparent"; border.width: 2; border.color: time.active ? theme.colors.accent : theme.colors.textMuted }
                    Text { anchors { left: dot.right; leftMargin: 12; right: size.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: time.text; color: time.enabled ? theme.colors.text : theme.quiet; font.pixelSize: 14; elide: Text.ElideRight }
                    Text { id: size; anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter } text: time.modelData.current ? Tr.t("filesCurrent") : Tr.size(Math.max(1000, time.modelData.size)); color: theme.colors.textMuted; font.pixelSize: 12 }
                }
            }
        }
        Rectangle {
            id: sight
            visible: times.visible && root.look.kind !== undefined
            anchors { left: parent.left; right: parent.right; top: times.bottom; bottom: buttons.top; margins: 20; topMargin: 12; bottomMargin: 14 }
            radius: 12
            color: theme.colors.surfaceAlt
            clip: true
            Image { visible: root.look.kind === "image"; anchors { fill: parent; margins: 8 } source: root.look.kind === "image" ? root.look.url : ""; sourceSize: Qt.size(900, 900); fillMode: Image.PreserveAspectFit; asynchronous: true; cache: false }
            Text { visible: root.look.kind === "text"; anchors { fill: parent; margins: 14 } text: root.look.text ?? ""; color: theme.colors.text; font.pixelSize: 13; lineHeight: 1.2; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        }
        Text { visible: root.current?.whole ?? false; anchors { left: parent.left; right: parent.right; top: head.bottom; margins: 20 } text: Tr.t("filesFolderText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.2; wrapMode: Text.WordWrap }
        Flow {
            id: buttons
            visible: root.current !== null
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 20 }
            spacing: 10
            PushButton {
                enabled: !keeper.busy && (root.current?.whole || root.picked !== null)
                text: Tr.t(root.current?.whole ? "filesRestoreFolder" : "filesRestore")
                onClicked: root.current.whole ? keeper.restoreFolder(root.chosen) : keeper.restore(root.chosen, root.picked.id)
            }
            PushButton { visible: !(root.current?.whole ?? true); enabled: root.picked !== null; kind: "soft"; text: Tr.t("filesOpen"); onClicked: keeper.openCopy(root.chosen, root.picked.id) }
            PushButton { kind: "soft"; enabled: !keeper.busy; text: Tr.t("filesForget"); onClicked: root.ask(Tr.t("filesForgetSure").arg(root.current.name), Tr.t("filesForgetText"), Tr.t("filesForget"), () => keeper.forget(root.chosen)) }
        }
    }
    Text {
        id: status
        visible: keeper.on
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: visible ? implicitHeight : 0
        text: keeper.busy || !root.summary.last ? Tr.t("filesLooking") : Tr.t("filesStatus").arg(Number(root.summary.files).toLocaleString(Qt.locale(), "f", 0)).arg(Tr.size(root.summary.old)).arg(root.when(root.summary.last))
        color: theme.colors.textMuted
        font.pixelSize: 12
        elide: Text.ElideRight
    }
}
