import QtQuick
import QtQuick.Controls.Basic

// What uses the space, the old versions of the system, and the clean-up. Nothing goes away without a box to tick.
Flickable {
    id: root

    property var disks: []
    property var generations: []
    property bool trashFilled: false
    property var chosen: ({}) // numbers of the generations to delete
    property bool everything: false
    property bool unfolded: false
    property string note: ""
    property var ticked: ({}) // paths of the residues to delete
    property bool doubts: false
    readonly property var certain: leftovers.residues.filter(residue => isCertain(residue))
    readonly property var uncertain: leftovers.residues.filter(residue => !isCertain(residue))
    readonly property var picked: leftovers.residues.filter(residue => ticked[residue.path])
    property var compression: ({}) // method, saved, date
    readonly property int count: Object.keys(chosen).length
    readonly property bool free: store.state === "idle" && store.pendingCount === 0 && !storage.measuring
    readonly property var system: disks.find(disk => disk.main) ?? null
    readonly property var sizes: storage.sizes
    readonly property bool known: (sizes.date ?? 0) > 0
    readonly property real used: system ? system.size - system.free : 0
    // A disk that compresses holds more than its real use: the parts are brought back to it.
    readonly property real total: (sizes.store ?? 0) + (sizes.home ?? 0) + (sizes.flatpak ?? 0)
    readonly property real scaling: total > used && total > 0 ? used / total : 1
    readonly property bool dark: theme.colors.window ? Qt.color(theme.colors.window).hslLightness < 0.5 : true
    // Checked for color blindness on both backgrounds. A part keeps its color.
    readonly property var parts: !known ? [] : [
        { name: "store", size: sizes.store ?? 0, tone: dark ? "#338ced" : "#257de0" },
        { name: "home", size: sizes.home ?? 0, tone: dark ? "#e76624" : "#f47230" },
        { name: "flatpak", size: sizes.flatpak ?? 0, tone: dark ? "#00a888" : "#00b894" },
        { name: "other", size: Math.max(0, used - total), tone: Qt.alpha(theme.colors.textMuted, 0.5) }
    ].map(part => Object.assign(part, { size: part.size * (part.name === "other" ? 1 : scaling) })).filter(part => part.size > 5e7)

    function size(bytes) { return Tr.size(bytes); }
    function isCertain(residue) { return residue.why === "gone" || residue.why === "flatpak"; }
    function weigh(residues) { return size(residues.reduce((sum, residue) => sum + residue.size, 0)); }
    function refresh() {
        compression = storage.compression();
        disks = storage.disks();
        generations = storage.generations();
        trashFilled = storage.trashFilled();
        const left = {};
        for (const entry of generations)
            if (chosen[entry.number] && !entry.state)
                left[entry.number] = true;
        chosen = left;
    }
    function tick(number, on) {
        const next = Object.assign({}, chosen);
        if (on)
            next[number] = true;
        else
            delete next[number];
        chosen = next;
    }
    // The ones in use never count, and stay.
    function tickOld() {
        const next = {};
        for (const entry of generations.slice(5))
            if (!entry.state)
                next[entry.number] = true;
        chosen = next;
        everything = true;
    }
    Component.onCompleted: {
        refresh();
        if (Date.now() / 1000 - (sizes.date ?? 0) > 86400)
            storage.measure();
    }
    Connections { target: storage; function onChanged() { root.refresh(); } }
    Connections {
        target: store
        property bool cleaned: false
        function onStateChanged() {
            if (store.task && store.task !== "compression" && (store.state === "done" || store.problem === "half"))
                cleaned = true;
            if (store.state !== "idle")
                return;
            root.refresh();
            if (cleaned)
                storage.measure();
            cleaned = false;
        }
    }

    Connections {
        target: leftovers
        function onChanged() {
            if (leftovers.scan !== "done")
                root.ticked = {};
        }
    }

    clip: true
    contentHeight: content.implicitHeight + 24
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    // ---- Are you sure ---- //
    Sheet {
        id: sure
        property string what: ""
        property bool agreed: false
        function ask(name) {
            what = name;
            agree.checked = false;
            open();
        }
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("sure-" + sure.what).replace("%1", sure.what === "residues" ? root.picked.length : root.count).replace("%2", root.weigh(root.picked)); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("sure-" + sure.what + "Text"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Text { visible: sure.what === "generations"; width: parent.width; text: Object.keys(root.chosen).reverse().join(", "); color: theme.colors.textMuted; font.pixelSize: 13; elide: Text.ElideRight; maximumLineCount: 3; wrapMode: Text.WordWrap }
            Flickable {
                visible: sure.what === "residues"
                width: parent.width
                height: Math.min(contentHeight, 180)
                contentHeight: paths.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { }
                Text { id: paths; width: parent.width - 12; text: root.picked.map(residue => residue.shown + "  ·  " + root.size(residue.size)).join("\n"); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.2; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
            }
            Check { id: agree; width: parent.width; text: Tr.t("sure-" + sure.what + "Agree") }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sure.close() }
                PushButton {
                    enabled: agree.checked && root.free
                    kind: sure.what === "optimise" ? "primary" : "danger"
                    text: Tr.t(sure.what === "optimise" ? "optimise" : sure.what === "store" ? "clean" : sure.what === "trash" ? "empty" : "delete")
                    onClicked: { sure.agreed = true; sure.close(); }
                }
            }
        }
        // Once it is closed: the window that comes next needs the keyboard.
        onClosed: {
            if (!agreed)
                return;
            agreed = false;
            if (what === "generations")
                store.clean(Object.keys(root.chosen));
            else if (what === "store")
                store.clean([]);
            else if (what === "optimise")
                store.optimise();
            else if (what === "residues")
                leftovers.erase(root.picked.map(residue => residue.path));
            else
                root.note = storage.emptyTrash() ? "" : Tr.t("trashLeft");
        }
    }

    component Card: Rectangle {
        id: card
        default property alias inside: box.data
        property string title
        property string about
        width: content.width
        height: box.implicitHeight + 40
        radius: 16
        color: theme.colors.surface
        border.width: 1
        border.color: theme.colors.border
        Column {
            id: box
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            spacing: 14
            Column {
                width: parent.width
                spacing: 4
                Text { width: parent.width; text: card.title; color: theme.colors.text; font.pixelSize: 17; font.weight: Font.Bold; elide: Text.ElideRight; textFormat: Text.PlainText }
                Text { visible: text !== ""; width: parent.width; text: card.about; color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
            }
        }
    }
    component Quiet: Text { color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }

    // What an application left: its folder, its size and why it is here.
    component Residue: Item {
        id: residue
        required property var modelData
        width: parent.width
        height: said.implicitHeight + 12
        Column {
            id: said
            anchors { left: parent.left; right: see.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 2
            Check {
                width: parent.width
                enabled: root.free && !leftovers.erasing
                font.pixelSize: 14
                text: residue.modelData.shown + "  ·  " + root.size(residue.modelData.size)
                checked: root.ticked[residue.modelData.path] ?? false
                onToggled: { root.ticked = Object.assign({}, root.ticked, { [residue.modelData.path]: checked }); checked = Qt.binding(() => root.ticked[residue.modelData.path] ?? false); }
            }
            Quiet {
                width: parent.width
                leftPadding: 36
                textFormat: Text.PlainText
                text: Tr.t("residue-" + residue.modelData.why).replace("%1", () => residue.modelData.app) + " " + Tr.t("residueDate").arg(residue.modelData.date.toLocaleString(Qt.locale(), Tr.french ? "d MMM yyyy" : "MMM d, yyyy"))
            }
        }
        PushButton { id: see; anchors { right: parent.right; verticalCenter: parent.verticalCenter } implicitHeight: 32; font.pixelSize: 13; kind: "soft"; text: Tr.t("residueSee"); Accessible.name: text + " " + residue.modelData.shown; onClicked: storage.open(residue.modelData.path) }
    }

    // One thing to clean: what it is, and its button.
    component Job: Item {
        id: job
        property string title
        property string about
        property string label
        signal asked()
        width: parent.width
        height: Math.max(words.implicitHeight, 40)
        Column {
            id: words
            anchors { left: parent.left; right: go.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 3
            Text { width: parent.width; text: job.title; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Quiet { width: parent.width; text: job.about }
        }
        PushButton { id: go; anchors { right: parent.right; verticalCenter: parent.verticalCenter } kind: "soft"; text: job.label; onClicked: job.asked() }
    }

    Column {
        id: content
        width: root.width - 12
        spacing: 14

        Item {
            width: parent.width
            height: 40
            Text { anchors.verticalCenter: parent.verticalCenter; text: Tr.t("storage"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
            PushButton { anchors { right: parent.right; verticalCenter: parent.verticalCenter } kind: "soft"; enabled: !storage.measuring && store.state === "idle"; text: Tr.t(storage.measuring ? "measuring" : "measure"); onClicked: storage.measure() }
        }

        // ---- Space ---- //
        Card {
            title: root.system ? Tr.t("spaceLeft").arg(root.size(root.system.free)).arg(root.size(root.system.size)) : Tr.t("space")
            about: root.known ? Tr.t("measured").arg(new Date(root.sizes.date * 1000).toLocaleString(Qt.locale(), Tr.french ? "d MMMM, HH:mm" : "MMMM d, HH:mm")) + (root.scaling < 1 ? " " + Tr.t("compressed") : "") : Tr.t(storage.measuring ? "measuringText" : "measureNone")

            Row {
                id: bar
                width: parent.width
                height: 24
                spacing: 2
                Accessible.role: Accessible.Graphic
                Accessible.name: root.parts.map(part => Tr.t("part-" + part.name) + " " + root.size(part.size)).join(", ")
                readonly property real room: width - spacing * Math.max(1, root.parts.length)
                function of(bytes) { return root.system ? Math.max(3, room * bytes / root.system.size) : 0; }
                Repeater {
                    model: root.known ? root.parts : [{ name: "used", size: root.used, tone: theme.colors.textMuted }]
                    Rectangle {
                        id: part
                        required property var modelData
                        required property int index
                        width: bar.of(modelData.size)
                        height: bar.height
                        topLeftRadius: index === 0 ? 4 : 0
                        bottomLeftRadius: topLeftRadius
                        color: modelData.tone
                        opacity: over.hovered ? 0.8 : 1
                        HoverHandler { id: over }
                        ToolTip {
                            id: hint
                            visible: over.hovered
                            text: Tr.t("part-" + part.modelData.name) + "  ·  " + root.size(part.modelData.size)
                            contentItem: Text { text: hint.text; color: theme.colors.text; font.pixelSize: 12 }
                            background: Rectangle { radius: 8; color: theme.colors.surfaceAlt; border.width: 1; border.color: theme.colors.border }
                        }
                    }
                }
                Rectangle {
                    width: Math.max(0, bar.width - x)
                    height: bar.height
                    topRightRadius: 4
                    bottomRightRadius: 4
                    color: theme.colors.surfaceAlt
                }
            }
            Flow {
                visible: root.known
                width: parent.width
                spacing: 20
                Repeater {
                    model: root.system ? root.parts.concat([{ name: "free", size: root.system.free, tone: theme.colors.surfaceAlt }]) : []
                    Row {
                        id: entry
                        required property var modelData
                        spacing: 8
                        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 12; height: 12; radius: 4; color: entry.modelData.tone }
                        Text { text: Tr.t("part-" + entry.modelData.name); color: theme.colors.textMuted; font.pixelSize: 13 }
                        Text { text: root.size(entry.modelData.size); color: theme.colors.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                    }
                }
            }

            // Whether the disk compresses, and what it really spares.
            Item {
                id: squeeze
                visible: root.compression.method !== undefined
                readonly property bool on: (root.compression.method ?? "") !== ""
                readonly property bool measured: root.compression.saved !== undefined
                width: parent.width
                height: Math.max(told.implicitHeight, 40)
                Icon { id: mark; anchors { left: parent.left; verticalCenter: parent.verticalCenter } width: 26; height: 26; name: squeeze.on ? "check" : "close"; color: squeeze.on ? theme.colors.accent : theme.quiet }
                Column {
                    id: told
                    anchors { left: mark.right; leftMargin: 12; right: weighing.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    spacing: 3
                    Text { width: parent.width; text: (squeeze.on ? Tr.t("compressionOn").arg(root.compression.method) : Tr.t("compressionOff")) + (squeeze.measured && root.compression.saved >= 1e6 ? "  ·  " + Tr.t("compressionSaved").arg(root.size(root.compression.saved)) : ""); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
                    Quiet { width: parent.width; text: !squeeze.on ? Tr.t("compressionOffText") : squeeze.measured ? (root.compression.saved < 1e6 ? Tr.t("compressionNothing") + " " : "") + Tr.t("compressionDate").arg(new Date(root.compression.date * 1000).toLocaleString(Qt.locale(), Tr.french ? "d MMMM, HH:mm" : "MMMM d, HH:mm")) : Tr.t("compressionText") }
                }
                PushButton { id: weighing; visible: squeeze.on; anchors { right: parent.right; verticalCenter: parent.verticalCenter } enabled: root.free; kind: "soft"; text: Tr.t(squeeze.measured ? "measure" : "compressionMeasure"); onClicked: store.readCompression() }
            }

            // The folders of the user, compared to the biggest one.
            Column {
                visible: root.known && (root.sizes.folders ?? []).length > 0
                width: parent.width
                spacing: 2
                AbstractButton {
                    id: fold
                    width: parent.width
                    height: 32
                    text: Tr.t("folders")
                    onClicked: root.unfolded = !root.unfolded
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle { radius: 8; color: "transparent"; border.width: fold.visualFocus ? 2 : 0; border.color: theme.colors.accent }
                    contentItem: Item {
                        Icon { id: arrow; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; name: "back"; color: theme.quiet; rotation: root.unfolded ? 270 : 180; Behavior on rotation { NumberAnimation { duration: Motion.quick } } }
                        Text { anchors { left: arrow.right; leftMargin: 8; verticalCenter: parent.verticalCenter } text: fold.text; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                    }
                }
                Repeater {
                    model: root.unfolded ? root.sizes.folders.filter(folder => folder.size > 1e7) : []
                    AbstractButton {
                        id: folder
                        required property var modelData
                        width: parent.width
                        height: 34
                        text: modelData.name
                        onClicked: storage.open(modelData.path)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 8; color: folder.hovered ? theme.colors.surfaceHover : "transparent"; border.width: folder.visualFocus ? 2 : 0; border.color: theme.colors.accent }
                        contentItem: Item {
                            Text { id: called; anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter } width: parent.width * 0.42; text: folder.text; color: theme.colors.text; font.pixelSize: 13; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                            Item {
                                anchors { left: called.right; leftMargin: 10; right: weight.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                                height: 8
                                Rectangle { width: Math.max(3, parent.width * folder.modelData.size / root.sizes.folders[0].size); height: parent.height; topRightRadius: 4; bottomRightRadius: 4; color: root.dark ? "#e76624" : "#f47230" }
                            }
                            Text { id: weight; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } width: 72; horizontalAlignment: Text.AlignRight; text: root.size(folder.modelData.size * root.scaling); color: theme.colors.textMuted; font.pixelSize: 13 }
                        }
                    }
                }
            }
        }

        // ---- Other disks ---- //
        Card {
            visible: root.disks.length > 1
            title: Tr.t("disksOther")
            Repeater {
                model: root.disks.filter(disk => !disk.main)
                Column {
                    id: disk
                    required property var modelData
                    readonly property real share: 1 - modelData.free / modelData.size
                    readonly property bool full: share > 0.95 && !modelData.fixed
                    width: parent.width
                    spacing: 6
                    Item {
                        width: parent.width
                        height: 18
                        Text { anchors { left: parent.left; right: rest.left; rightMargin: 12 } text: (disk.modelData.name ? disk.modelData.name + "  ·  " : "") + disk.modelData.path; color: theme.colors.text; font.pixelSize: 13; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                        Text { id: rest; anchors.right: parent.right; text: Tr.t(disk.full ? "spaceFull" : "spaceLeft").arg(root.size(disk.modelData.free)).arg(root.size(disk.modelData.size)); color: disk.full ? theme.colors.warning : theme.colors.textMuted; font.pixelSize: 13 }
                    }
                    Rectangle {
                        width: parent.width
                        height: 8
                        radius: 4
                        color: theme.colors.surfaceAlt
                        Rectangle { width: Math.max(3, parent.width * disk.share); height: parent.height; radius: 4; color: disk.full ? theme.colors.warning : theme.colors.textMuted }
                    }
                }
            }
        }

        // ---- Clean-up ---- //
        Card {
            title: Tr.t("cleaning")
            about: store.pendingCount > 0 ? Tr.t("historyBusy") : ""
            Job {
                enabled: root.free
                title: Tr.t("cleanStore")
                about: Tr.t("cleanStoreText") + (root.known && !storage.measuring ? " " + (root.sizes.unused > 5e7 ? Tr.t("cleanStoreSize").arg(root.size(root.sizes.unused * root.scaling)) : Tr.t("cleanStoreNone")) : "")
                label: Tr.t("clean")
                onAsked: sure.ask("store")
            }
            Rectangle { width: parent.width; height: 1; color: theme.colors.border }
            Job {
                enabled: root.free
                title: Tr.t("optimiseStore")
                about: Tr.t("optimiseStoreText") + (storage.optimised() ? " " + Tr.t("optimiseAlready") : "")
                label: Tr.t("optimise")
                onAsked: sure.ask("optimise")
            }
            Rectangle { width: parent.width; height: 1; color: theme.colors.border }
            Job {
                enabled: root.trashFilled
                title: Tr.t("trash")
                about: root.note ? root.note : Tr.t(root.trashFilled ? "trashText" : "trashEmpty")
                label: Tr.t("empty")
                onAsked: sure.ask("trash")
            }
        }

        // ---- Residues ---- //
        Card {
            id: remains
            readonly property bool done: leftovers.scan === "done"
            readonly property int most: 30
            property bool all: false
            title: Tr.t("residues")
            about: Tr.t("residuesText")
            Text { visible: remains.done && root.certain.length > 0; width: parent.width; text: Tr.t("residuesCertain").arg(root.certain.length).arg(root.weigh(root.certain)); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Column {
                visible: remains.done && root.certain.length > 0
                width: parent.width
                Repeater { model: root.certain; Residue { } }
            }
            Quiet {
                visible: leftovers.scan !== "" && !(remains.done && root.certain.length > 0)
                width: parent.width
                color: leftovers.scan === "failed" ? theme.colors.warning : theme.quiet
                text: Tr.t(leftovers.scan === "scanning" ? "residuesScanning" : leftovers.scan === "failed" ? "residuesFailed" : "residuesNone")
            }
            Column {
                visible: remains.done && root.uncertain.length > 0
                width: parent.width
                spacing: 6
                AbstractButton {
                    id: doubt
                    width: parent.width
                    height: 32
                    text: Tr.t("residuesUncertain").arg(root.uncertain.length).arg(root.weigh(root.uncertain))
                    onClicked: root.doubts = !root.doubts
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle { radius: 8; color: "transparent"; border.width: doubt.visualFocus ? 2 : 0; border.color: theme.colors.accent }
                    contentItem: Item {
                        Icon { id: turn; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; name: "back"; color: theme.quiet; rotation: root.doubts ? 270 : 180; Behavior on rotation { NumberAnimation { duration: Motion.quick } } }
                        Text { anchors { left: turn.right; leftMargin: 8; verticalCenter: parent.verticalCenter } text: doubt.text; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                    }
                }
                Quiet { visible: root.doubts; width: parent.width; color: theme.colors.warning; text: Tr.t("residuesUncertainText") }
                Repeater { model: !root.doubts ? [] : remains.all ? root.uncertain : root.uncertain.slice(0, remains.most); Residue { } }
                PushButton { visible: root.doubts && !remains.all && root.uncertain.length > remains.most; kind: "soft"; text: Tr.t("showAll").arg(root.uncertain.length); onClicked: remains.all = true }
            }
            DataReport { visible: text !== "" && leftovers.scan !== ""; width: parent.width }
            Flow {
                width: parent.width
                spacing: 10
                PushButton { visible: root.picked.length > 0; enabled: root.free && !leftovers.erasing; kind: "danger"; text: Tr.t("residuesDelete").arg(root.weigh(root.picked)); onClicked: sure.ask("residues") }
                PushButton { visible: remains.done && root.certain.some(residue => !root.ticked[residue.path]); enabled: root.free && !leftovers.erasing; kind: "soft"; text: Tr.t("residuesAll"); onClicked: root.ticked = root.certain.reduce((all, residue) => Object.assign(all, { [residue.path]: true }), Object.assign({}, root.ticked)) }
                PushButton { visible: root.picked.length > 0; kind: "soft"; text: Tr.t("generationsNone"); onClicked: root.ticked = {} }
                PushButton { enabled: root.free && leftovers.scan !== "scanning" && !leftovers.erasing; kind: "soft"; text: Tr.t(leftovers.scan === "" || leftovers.scan === "scanning" ? "residuesLook" : "residuesAgain"); onClicked: { root.ticked = {}; leftovers.look(); } }
            }
        }

        // ---- Generations ---- //
        Card {
            id: versions
            readonly property int most: 8
            title: Tr.t("generations").arg(root.generations.length)
            about: Tr.t("generationsText")
            Column {
                width: parent.width
                spacing: 2
                Repeater {
                    model: root.everything ? root.generations : root.generations.slice(0, versions.most)
                    Item {
                        id: line
                        required property var modelData
                        width: parent.width
                        height: 38
                        Check {
                            id: box
                            anchors { left: parent.left; right: state.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                            enabled: line.modelData.state === "" && root.free
                            opacity: line.modelData.state ? 0.6 : 1
                            checked: root.chosen[line.modelData.number] ?? false
                            onToggled: { root.tick(line.modelData.number, checked); checked = Qt.binding(() => root.chosen[line.modelData.number] ?? false); }
                            font.pixelSize: 14
                            text: Tr.t("generationOf").arg(line.modelData.number).arg(line.modelData.date.toLocaleString(Qt.locale(), Tr.french ? "d MMM yyyy, HH:mm" : "MMM d yyyy, HH:mm"))
                        }
                        Text {
                            id: state
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            text: line.modelData.state ? Tr.t("generation-" + line.modelData.state) : line.modelData.version
                            color: line.modelData.state ? theme.colors.accent : theme.colors.textMuted
                            font.pixelSize: 12
                            font.weight: line.modelData.state ? Font.DemiBold : Font.Normal
                            textFormat: Text.PlainText
                        }
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: 10
                PushButton { enabled: root.count > 0 && root.free; kind: "danger"; text: root.count > 0 ? Tr.t("generationsDelete").arg(root.count) : Tr.t("delete"); onClicked: sure.ask("generations") }
                PushButton { visible: root.generations.length > 5; enabled: root.free; kind: "soft"; text: Tr.t("generationsOld"); onClicked: root.tickOld() }
                PushButton { visible: root.count > 0; kind: "soft"; text: Tr.t("generationsNone"); onClicked: root.chosen = {} }
                PushButton { visible: root.generations.length > versions.most; kind: "soft"; text: root.everything ? Tr.t("showLess") : Tr.t("showAll").arg(root.generations.length); onClicked: root.everything = !root.everything }
            }
        }
    }
}
