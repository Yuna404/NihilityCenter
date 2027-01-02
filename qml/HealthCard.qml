import QtQuick

// Whether the computer is fine. What is not comes first, each with the button that helps.
Rectangle {
    id: root

    property bool restart: false
    signal pageAsked(string page)

    readonly property bool dark: theme.colors.window ? Qt.color(theme.colors.window).hslLightness < 0.5 : true
    readonly property bool known: health.checks.length > 0
    readonly property var all: {
        const list = health.checks.slice();
        if (restart)
            list.push({ id: "restart", state: "note" });
        if (updates.available && updates.state === "ready")
            list.push({ id: "updates", state: updates.fresh ? "note" : "good" });
        if (store.configured)
            list.push({ id: "backup", state: backups.items.length > 0 ? "good" : "note" });
        return list;
    }
    readonly property var wrong: all.filter(check => check.state !== "good" && !theme.hidden.includes(nameOf(check))).sort((a, b) => (b.state === "bad") - (a.state === "bad"))
    readonly property bool bad: wrong.some(check => check.state === "bad")
    readonly property color tone: !known ? theme.colors.textMuted : bad ? theme.colors.danger : wrong.length > 0 ? theme.colors.warning : dark ? "#4cc38a" : "#1a7f4b"
    // Two disks with room are one line.
    readonly property var fine: all.filter((check, index) => check.state === "good" && !all.some((other, place) => other.id === check.id && (other.state !== "good" || place < index)))

    // With its number: it comes back when it grows.
    function nameOf(check) { return ["health", check.id, check.name ?? "", check.value ?? ""].join(":"); }
    function canHide(check) { return ["damage", "crash", "battery", "backup"].includes(check.id); }
    function help(check) {
        if (check.id === "service")
            health.startAgain(check.unit, check.user);
        else if (check.id === "crash")
            app.openOther("nihility-store");
        else
            pageAsked(({ space: "storage", updates: "updates", backup: "backup" })[check.id]);
    }
    function titleOf(check) {
        const title = Tr.t("hlTitle-" + check.id);
        return check.id === "space" ? title.arg(Tr.size(check.value)) : check.id === "crash" ? title.arg(check.name).arg(check.value)
            : ["damage", "battery"].includes(check.id) ? title.arg(check.value) : title.includes("%1") ? title.arg(check.name) : title;
    }

    Component.onCompleted: {
        health.look();
        backups.reload();
        if (updates.available && updates.state === "idle")
            updates.check();
    }

    width: parent.width
    height: content.implicitHeight + 40
    radius: 18
    color: theme.card
    border.width: 1
    border.color: wrong.length > 0 ? Qt.alpha(tone, 0.6) : theme.colors.border

    Column {
        id: content
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
        spacing: 14

        Item {
            width: parent.width
            height: Math.max(54, words.implicitHeight)
            Rectangle {
                id: sign
                anchors.verticalCenter: parent.verticalCenter
                width: 54
                height: 54
                radius: 27
                color: Qt.alpha(root.tone, 0.16)
                Icon { anchors.centerIn: parent; width: 30; height: 30; name: root.wrong.length > 0 ? "warning" : root.known ? "shield" : "search"; color: root.tone }
            }
            Column {
                id: words
                anchors { left: sign.right; leftMargin: 16; right: again.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                spacing: 3
                Text { width: parent.width; text: !root.known ? Tr.t("hlLook") : root.wrong.length === 0 ? Tr.t("hlGood") : root.wrong.length === 1 ? Tr.t("hlNote") : Tr.t("hlNotes").arg(root.wrong.length); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
                Text { visible: root.known && root.wrong.length === 0; width: parent.width; text: Tr.t("hlGoodText"); color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }
            }
            PushButton { id: again; anchors { right: parent.right; verticalCenter: parent.verticalCenter } kind: "soft"; enabled: !health.busy; text: Tr.t("hlAgain"); onClicked: { health.look(); backups.reload(); } }
        }

        Repeater {
            model: root.known ? root.wrong : []
            Rectangle {
                id: line
                required property var modelData
                readonly property string button: ["space", "service", "crash", "updates", "backup"].includes(modelData.id) ? Tr.t("hlDo-" + modelData.id) : ""
                readonly property bool narrow: width < 620
                width: content.width
                height: (narrow ? text.implicitHeight + side.height + 10 : Math.max(text.implicitHeight, side.height)) + 26
                radius: 13
                color: modelData.state === "bad" ? theme.colors.dangerSoft : theme.colors.warningSoft
                Column {
                    id: text
                    x: 16
                    y: line.narrow ? 13 : (parent.height - height) / 2
                    width: parent.width - 32 - (line.narrow || side.width === 0 ? 0 : side.width + 16)
                    spacing: 3
                    Text { width: parent.width; text: root.titleOf(line.modelData); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                    Text { width: parent.width; text: line.modelData.id === "restart" ? Tr.t("restart") : Tr.t("hlText-" + line.modelData.id); color: theme.colors.text; opacity: 0.8; font.pixelSize: 13; lineHeight: 1.1; wrapMode: Text.WordWrap }
                }
                Row {
                    id: side
                    x: line.narrow ? 16 : parent.width - width - 14
                    y: line.narrow ? parent.height - height - 13 : (parent.height - height) / 2
                    spacing: 8
                    PushButton { visible: root.canHide(line.modelData); kind: "soft"; text: Tr.t("hlHide"); onClicked: theme.hide(root.nameOf(line.modelData)) }
                    PushButton { visible: line.button !== ""; enabled: !health.busy; text: line.button; onClicked: root.help(line.modelData) }
                }
            }
        }

        Flow {
            visible: root.known
            width: parent.width
            spacing: 8
            Repeater {
                model: root.fine
                Rectangle {
                    id: chip
                    required property var modelData
                    width: inside.width + 24
                    height: 30
                    radius: 15
                    color: theme.colors.surfaceAlt
                    Row {
                        id: inside
                        anchors.centerIn: parent
                        spacing: 7
                        Text { text: "✓"; color: root.dark ? "#4cc38a" : "#1a7f4b"; font.pixelSize: 13; font.weight: Font.Bold }
                        Text { text: chip.modelData.id === "battery" ? Tr.t("hl-battery").arg(chip.modelData.value) : Tr.t("hl-" + chip.modelData.id); color: theme.quiet; font.pixelSize: 13 }
                    }
                }
            }
        }
    }
}
