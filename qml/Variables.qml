import QtQuick
import QtQuick.Controls.Basic

// The variables of games, with what they do in plain words: for one game as a line to paste, or for all of them.
Item {
    id: root
    Component.onCompleted: gaming.refresh()
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) gaming.refresh(); } }

    property string proton: "wineland"
    property string target: "one"
    property var chosen: ({}) // for one game
    property bool everyCard: !gaming.card
    readonly property bool everywhere: target === "all"
    readonly property var values: everywhere ? gaming.everywhere : chosen
    readonly property string wanted: search.text.trim()
    readonly property string brand: /^rx|^amd/.test(gaming.card) ? "amd" : /^rtx|^gtx/.test(gaming.card) ? "nvidia" : gaming.card ? "intel" : ""

    // The same variable can be there twice, with another use: its value makes the difference.
    function key(item) { return item.name + (item.value === "0" ? "-0" : ""); }
    function fits(item) {
        return (item.protons === "all" || item.protons.split(" ").includes(proton)) && (everyCard || !item.gpu || item.gpu.split(" ").includes(brand))
            && (wanted === "" || Tr.has(Tr.t("gv-" + key(item)) + " " + Tr.t("gvText-" + key(item)) + " " + item.name, wanted));
    }
    // Asking for HDR and refusing it cannot go together.
    readonly property var opposites: ({ DXVK_HDR: "DXVK_NO_HDR", DXVK_NO_HDR: "DXVK_HDR" })
    function put(item, value) {
        const other = value === "" ? "" : opposites[item.name] ?? "";
        const company = Object.assign({}, item.with ?? {}); // what goes in and out with it
        if (value === "")
            Object.keys(company).forEach(name => company[name] = "");
        if (everywhere) {
            const one = company;
            one[item.name] = value;
            if (values[other])
                one[other] = "";
            gaming.set(one);
            return;
        }
        const next = Object.assign({}, chosen);
        delete next[other];
        for (const name in company)
            value === "" ? delete next[name] : next[name] = company[name];
        if (value === "")
            delete next[item.name];
        else
            next[item.name] = value;
        chosen = next;
    }

    component Line: Setting {
        id: line
        required property var modelData
        readonly property string value: root.values[modelData.name] ?? ""
        readonly property bool on: modelData.kind === "switch" ? value === modelData.value : value !== ""
        name: Tr.t("gv-" + root.key(modelData))
        note: Tr.t("gvText-" + root.key(modelData)) + (modelData.risk ? " " + Tr.t("gvRisk-" + modelData.risk) : "")
        Row {
            spacing: 14
            Text { anchors.verticalCenter: parent.verticalCenter; visible: root.width > 760; text: line.modelData.name + (line.modelData.kind === "switch" ? "=" + line.modelData.value : ""); color: line.on ? theme.colors.accent : theme.quiet; font.family: "monospace"; font.pixelSize: 11 }
            Badge { visible: !!line.modelData.risk; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("gvCareful"); tone: theme.colors.warning; fill: theme.colors.warningSoft }
            Loader {
                anchors.verticalCenter: parent.verticalCenter
                enabled: !root.everywhere || gaming.writable
                sourceComponent: line.modelData.kind === "switch" ? box : line.modelData.kind === "choice" ? list : line.modelData.kind === "text" ? monitor : field
            }
        }
        Component { id: box; Check { width: 24; height: 38; checked: line.on; Accessible.name: line.name; nextCheckState: () => checkState; onClicked: root.put(line.modelData, line.on ? "" : line.modelData.value) } }
        Component { id: list; Choice { width: 190; values: [""].concat(line.modelData.choices); current: line.value; label: value => value === "" ? Tr.t("gvOff") : Tr.words["gvValue-" + line.modelData.name + "-" + value] ? Tr.t("gvValue-" + line.modelData.name + "-" + value) : value; Accessible.name: line.name; onPicked: value => root.put(line.modelData, value) } }
        Component { id: monitor; ScreenChoice { value: line.value; name: line.name; onPicked: value => root.put(line.modelData, value) } }
        Component {
            id: field
            Field {
                width: 110
                horizontalAlignment: Text.AlignHCenter
                placeholderText: "60"
                Accessible.name: line.name
                text: line.value
                validator: RegularExpressionValidator { regularExpression: /([1-9][0-9]{1,3})?/ }
                onEditingFinished: if (text !== line.value) root.put(line.modelData, text)
            }
        }
    }

    TunePage {
        anchors { fill: parent; bottomMargin: bar.height }
        title: Tr.t("variables")
        text: Tr.t("variablesText")
        compositing: false
        problem: root.everywhere && (!gaming.writable || gaming.failed) ? Tr.t("gmLocked") : ""
        ready: true

        TuneCard {
            title: ""
            Setting { name: Tr.t("gvProton"); note: Tr.t("gvProtonText"); Segments { name: Tr.t("gvProton"); values: ["wineland", "cachyos", "ge"]; current: root.proton; label: value => ({ wineland: "Wineland", cachyos: "CachyOS", ge: "GE" })[value]; onPicked: value => { root.proton = value; root.chosen = {}; if (value !== "wineland") root.target = "one"; } } }
            Setting { name: Tr.t("gvTarget"); note: Tr.t(root.proton !== "wineland" ? "gvTargetOnly" : root.everywhere ? "gvTargetText-all" : "gvTargetText-one"); Segments { name: Tr.t("gvTarget"); values: root.proton === "wineland" ? ["one", "all"] : ["one"]; current: root.target; label: value => Tr.t("gvTarget-" + value); onPicked: value => root.target = value } }
            Setting { visible: gaming.card !== ""; name: Tr.t("gvEveryCard"); note: Tr.t("gvEveryCardText"); Check { width: 24; height: 38; checked: root.everyCard; Accessible.name: Tr.t("gvEveryCard"); nextCheckState: () => checkState; onClicked: root.everyCard = !root.everyCard } }
        }
        Note { visible: root.everywhere; text: Tr.t("gmEverywhereWarning") }
        Field { id: search; finder: true; width: parent.width; placeholderText: Tr.t("gvSearch"); Accessible.name: Tr.t("gvSearch") }
        Repeater {
            model: gaming.groups
            TuneCard {
                id: group
                required property var modelData
                readonly property var items: modelData.items.filter(item => root.fits(item))
                readonly property int active: items.filter(item => item.kind === "switch" ? root.values[item.name] === item.value : !!root.values[item.name]).length
                visible: items.length > 0
                title: Tr.t("gvGroup-" + modelData.id)
                aside: active > 0 ? Tr.t(active > 1 ? "gvActives" : "gvActive").arg(active) : ""
                Text { width: parent.width; bottomPadding: 6; text: Tr.t("gvGroupText-" + group.modelData.id); color: theme.quiet; font.pixelSize: 12; wrapMode: Text.WordWrap }
                Repeater { model: group.items; Line { } }
            }
        }
        Text { visible: !gaming.groups.some(group => group.items.some(item => root.fits(item))); text: Tr.t("tplNothing"); color: theme.quiet; font.pixelSize: 14 }
    }

    // Always in sight: the list is long.
    Rectangle {
        id: bar
        readonly property bool shown: !root.everywhere && Object.keys(root.chosen).length > 0
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; rightMargin: 12 }
        height: shown ? Math.min(command.implicitHeight + 36, root.height * 0.45) : 0
        visible: height > 0
        clip: true
        radius: 16
        color: theme.card
        border.width: 1
        border.color: Qt.alpha(theme.colors.accent, 0.6)
        Behavior on height { NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
        Flickable {
            anchors { fill: parent; margins: 18 }
            contentHeight: command.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            CommandBox { id: command; width: parent.width; variables: Object.entries(root.chosen) }
        }
    }
}
