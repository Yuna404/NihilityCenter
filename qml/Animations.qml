import QtQuick
import QtQuick.Controls.Basic

// The movements of the windows: how fast, how they stop, and which ones.
TunePage {
    id: root
    title: Tr.t("motion")
    text: Tr.t("motionText").arg(compositor.name)

    readonly property var items: compositor.pages.motion ?? []
    readonly property var values: compositor.values
    readonly property bool on: values.animOn !== false
    readonly property var kinds: [...new Set(items.map(item => item.group))].filter(group => group !== "all")
    readonly property var usual: kinds.filter(kind => ["open", "close", "move", "resize", "space", "overview", "scroll"].includes(kind))
    readonly property bool springs: items.some(item => item.id === "speed-open") // each movement has its own speed
    readonly property var times: kinds.map(kind => values["speed-" + kind]).filter(time => time > 0).sort((one, other) => one - other)
    readonly property real time: springs ? times[Math.floor(times.length / 2)] ?? 250 : 250 * (values.animSlow ?? 1)
    readonly property var feels: [...new Set(usual.map(kind => values["feel-" + kind]).filter(feel => feel > 0).map(root.near))]
    readonly property real feel: feels.length === 1 ? feels[0] : -1

    function has(id) { return items.some(item => item.id === id); }
    function near(damping) { return damping > 0.95 ? 1 : damping > 0.75 ? 0.85 : 0.65; }
    function seconds(time) { return Number(time / 1000).toLocaleString(Qt.locale(Tr.french ? "fr_FR" : "en_US"), "f", 2) + " s"; }
    function all(what, value) {
        const next = {};
        for (const kind of kinds)
            if (has(what + "-" + kind))
                next[what + "-" + kind] = value;
        compositor.setAll(next);
    }

    component Kind: Setting {
        id: line
        required property string modelData
        readonly property string style: ({ open: "animIn", close: "animOut" })[modelData] ?? ""
        readonly property bool used: root.values["on-" + modelData] !== false
        name: Tr.t("motion-" + modelData)
        Row {
            spacing: 16
            Choice {
                visible: line.style !== "" && root.has(line.style)
                enabled: line.used
                width: 130
                Accessible.name: line.name
                values: root.items.find(item => item.id === line.style)?.choices ?? []
                current: root.values[line.style]
                label: value => value === "none" ? Tr.t("motionNone") : Tr.words["cmpValue-" + value] ? Tr.t("cmpValue-" + value) : String(value ?? "")
                onPicked: value => compositor.set(line.style, value)
            }
            PaceSlider { visible: root.has("speed-" + line.modelData); enabled: line.used; small: line.width < 620; name: line.name; value: root.values["speed-" + line.modelData] ?? 250; label: root.seconds; onPicked: value => compositor.set("speed-" + line.modelData, Math.round(value)) }
            Check { width: 24; height: 38; checked: line.used; Accessible.name: line.name; nextCheckState: () => checkState; onClicked: compositor.set("on-" + line.modelData, !line.used) }
        }
    }

    TuneCard {
        Setting {
            name: Tr.t("motionOn")
            Check { width: 24; height: 38; checked: root.on; Accessible.name: Tr.t("motionOn"); nextCheckState: () => checkState; onClicked: compositor.set("animOn", !root.on) }
        }
        Setting {
            name: Tr.t("motionSpeed")
            note: root.springs ? Tr.t("motionSpeedText") : ""
            enabled: root.on
            PaceSlider {
                name: Tr.t("motionSpeed")
                value: root.springs ? root.time : root.values.animSlow ?? 1
                slowest: root.springs ? 1200 : 4
                fastest: root.springs ? 80 : 0.25
                label: value => root.springs ? root.seconds(value) : Math.round(100 / value) + " %"
                onPicked: value => root.springs ? root.all("speed", Math.round(value)) : compositor.set("animSlow", Math.round(value * 100) / 100)
            }
        }
        Setting {
            visible: root.springs
            enabled: root.on
            name: Tr.t("motionFeel")
            note: Tr.t("motionFeelText")
            Segments { opacity: enabled ? 1 : 0.4; name: Tr.t("motionFeel"); values: [1, 0.85, 0.65]; current: root.feel; label: value => Tr.t(value === 1 ? "motionFeel-sharp" : value === 0.85 ? "motionFeel-soft" : "motionFeel-bouncy"); onPicked: value => root.all("feel", value) }
        }
        // What it looks like, with the same time and the same stop.
        Rectangle {
            id: stage
            property bool there: false
            function play() { if (root.on) there = !there; }
            readonly property string look: root.time + " " + root.feel
            onLookChanged: play()
            width: parent.width
            height: 96
            radius: 12
            color: theme.colors.surfaceAlt
            Rectangle {
                y: 16
                x: stage.there ? stage.width - width - 40 : 40
                width: 104
                height: 64
                radius: 9
                color: theme.colors.surface
                border.width: 2
                border.color: theme.colors.accent
                Row { x: 10; y: 9; spacing: 4; Repeater { model: 3; Rectangle { width: 6; height: 6; radius: 3; color: theme.colors.accent } } }
                Behavior on x { NumberAnimation { duration: root.time; easing { type: root.feel > 0 && root.feel < 0.95 ? Easing.OutBack : Easing.OutQuint; overshoot: root.feel < 0.75 ? 1.5 : 0.5 } } }
            }
            Text { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 } text: Tr.t("motionTry"); color: theme.quiet; font.pixelSize: 12 }
            TapHandler { onTapped: stage.play() }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }
        Item { width: 1; height: 6 }
    }
    TuneCard { title: Tr.t("motionEach"); enabled: root.on; opacity: root.on ? 1 : 0.5; Repeater { model: root.usual; Kind { } } }
    TuneCard { visible: root.kinds.length > root.usual.length; title: Tr.t("motionOthers"); foldable: true; open: false; enabled: root.on; opacity: root.on ? 1 : 0.5; Repeater { model: root.kinds.filter(kind => !root.usual.includes(kind)); Kind { } } }
}
