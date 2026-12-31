import QtQuick
import QtQuick.Controls.Basic

// Every version of the system that is kept: to go back to one, or to delete the old ones.
Sheet {
    id: root

    property var entries: []
    property var chosen: ({}) // numbers of the ones to delete
    property bool sure: false
    readonly property var numbers: Object.keys(chosen).reverse()
    readonly property bool free: store.configured && store.state === "idle" && store.pendingCount === 0
    signal backAsked(var entry)
    signal limitAsked(int count)

    width: Math.min(620, parent.width - 60)
    onAboutToShow: {
        entries = storage.generations();
        chosen = {};
        sure = false;
        agree.checked = false;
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
        chosen = entries.slice(5).filter(entry => !entry.state).reduce((all, entry) => Object.assign(all, { [entry.number]: true }), {});
    }
    // What the disk gives back is measured again.
    Connections {
        target: store
        property bool cleaned: false
        function onStateChanged() {
            if (["clean", "keep"].includes(store.task) && (store.state === "done" || store.problem === "half"))
                cleaned = true;
            if (store.state !== "idle" || !cleaned)
                return;
            cleaned = false;
            storage.measure();
        }
    }
    // Once it is closed: the window of the password needs the keyboard.
    property var next: null
    onClosed: {
        const action = next;
        next = null;
        if (action)
            action();
    }

    contentItem: Column {
        spacing: 14
        Text { width: parent.width; text: root.sure ? Tr.t("sure-generations").arg(root.numbers.length) : Tr.t("versionsAll").arg(root.entries.length); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
        Text { width: parent.width; text: Tr.t(root.sure ? "sure-generationsText" : "versionsText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Text { visible: root.sure; width: parent.width; text: root.numbers.map(number => Tr.t("versionNumber").arg(number)).join(", "); color: theme.colors.textMuted; font.pixelSize: 13; elide: Text.ElideRight; maximumLineCount: 3; wrapMode: Text.WordWrap }
        ListView {
            visible: !root.sure
            width: parent.width
            height: Math.min(contentHeight, Math.max(130, (root.parent?.height ?? 800) - 380))
            clip: true
            model: root.entries
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            delegate: Item {
                id: row
                required property var modelData
                width: ListView.view.width - 14
                height: 46
                Check {
                    id: box
                    anchors.verticalCenter: parent.verticalCenter
                    width: 24
                    // The ones in use cannot leave.
                    visible: row.modelData.state === "" && !row.modelData.chosen
                    enabled: root.free
                    checked: root.chosen[row.modelData.number] ?? false
                    Accessible.name: Tr.t("delete") + " " + row.modelData.number
                    onToggled: { root.tick(row.modelData.number, checked); checked = Qt.binding(() => root.chosen[row.modelData.number] ?? false); }
                }
                VersionLine {
                    anchors { left: parent.left; leftMargin: 38; right: parent.right; verticalCenter: parent.verticalCenter }
                    entry: row.modelData
                    free: root.free
                    onAsked: { root.next = () => root.backAsked(row.modelData); root.close(); }
                }
            }
        }
        VersionLimit { visible: !root.sure; width: parent.width; enabled: root.free; onPicked: count => { root.next = () => root.limitAsked(count); root.close(); } }
        Check { id: agree; visible: root.sure; width: parent.width; text: Tr.t("sure-generationsAgree") }
        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 10
            PushButton { visible: !root.sure; text: Tr.t("close"); kind: "soft"; onClicked: root.close() }
            PushButton {
                visible: root.numbers.length > 0
                // The sizes are read in the store: nothing leaves it meanwhile.
                enabled: root.free && !storage.measuring && (!root.sure || agree.checked)
                kind: "danger"
                text: storage.measuring ? Tr.t("measuring") : Tr.t("generationsDelete").arg(root.numbers.length)
                onClicked: {
                    if (!root.sure) {
                        root.sure = true;
                        return;
                    }
                    const numbers = root.numbers;
                    root.next = () => store.clean(numbers);
                    root.close();
                }
            }
            PushButton { visible: root.sure; kind: "soft"; text: Tr.t("cancel"); onClicked: { root.sure = false; agree.checked = false; } }
            PushButton { visible: !root.sure && root.entries.length > 5 && root.numbers.length === 0; enabled: root.free; kind: "soft"; text: Tr.t("generationsOld"); onClicked: root.tickOld() }
            PushButton { visible: !root.sure && root.numbers.length > 0; kind: "soft"; text: Tr.t("generationsNone"); onClicked: root.chosen = {} }
        }
    }
}
