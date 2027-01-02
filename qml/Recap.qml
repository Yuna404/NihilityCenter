import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects

// The hours of the player on one picture, to keep or to show: one year as Steam counted it, or since the beginning. Never one for the other.
TunePage {
    id: root
    title: Tr.t("reTitle")
    text: Tr.t("reText")
    compositing: false
    cards: true
    ready: true
    property bool ever: false // since the beginning, instead of the year
    property var life: ({})
    readonly property var year: ever ? life : recap.replay
    property string saved: ""
    property bool failed: false
    readonly property bool some: (year.minutes ?? 0) > 0
    // The numbers climb when the page opens.
    property real climb: 0
    NumberAnimation on climb { id: climbing; from: 0; to: 1; duration: 1600; easing.type: Easing.OutCubic; running: false }

    Component.onCompleted: { gaming.findGames(); life = recap.read(gaming.games); climbing.start(); }
    onEverChanged: { saved = ""; failed = false; climbing.restart(); }
    Connections { target: recap; function onChanged() { if (recap.state === "ready") climbing.restart(); } }

    function number(value) { return Math.round(value).toLocaleString(Qt.locale(), "f", 0); }
    function hours(minutes) { return number(minutes < 60 ? 1 : minutes / 60) + " h"; }
    function save() {
        climbing.complete();
        const file = recap.file(ever ? 0 : recap.year);
        failed = file === "" || !poster.grabToImage(result => {
            failed = !result.saveToFile(file);
            saved = failed ? "" : file;
        }, Qt.size(1920, 1080));
    }

    // The banner of a game, its place and its hours.
    component Place: Item {
        id: place
        property var game: ({})
        property int rank: 1
        property real unit: 1
        readonly property size drawn: Qt.size(width / unit * 2, height / unit * 2) // as large as in the saved picture
        Rectangle {
            id: mask
            anchors.fill: parent
            radius: 14 * place.unit
            visible: false
            layer.enabled: true
            layer.textureSize: place.drawn
            layer.smooth: true
        }
        Rectangle { anchors.fill: parent; radius: mask.radius; color: "#33ffffff" }
        Image {
            id: banner
            anchors.fill: parent
            source: place.game.banner ?? ""
            sourceSize.width: 920
            fillMode: Image.PreserveAspectCrop
            layer.enabled: true
            layer.textureSize: place.drawn
            layer.smooth: true
            layer.effect: MultiEffect { maskEnabled: true; maskSource: mask }
        }
        Text { visible: banner.status !== Image.Ready; anchors { fill: parent; margins: 12 * place.unit } text: place.game.name || Tr.t("reGone"); color: "white"; font.pixelSize: 20 * place.unit; font.weight: Font.Bold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap; elide: Text.ElideRight; textFormat: Text.PlainText }
        // Under the banner: the name of the game is often at the bottom of it.
        Text { anchors { left: parent.left; leftMargin: 4 * place.unit; top: parent.bottom; topMargin: 5 * place.unit } text: "#" + place.rank + "   " + root.hours((place.game.minutes ?? 0) * root.climb); color: "white"; font.pixelSize: 17 * place.unit; font.weight: Font.Bold }
    }
    component Fact: Column {
        id: fact
        property string value
        property string text
        property real unit: 1
        spacing: 2 * unit
        Text { width: parent.width; text: fact.value; color: "white"; font.pixelSize: 27 * fact.unit; font.weight: Font.Bold; elide: Text.ElideRight; textFormat: Text.PlainText }
        Text { width: parent.width; text: fact.text; color: "#d0ffffff"; font.pixelSize: 14 * fact.unit; lineHeight: 1.1; wrapMode: Text.WordWrap }
    }

    readonly property bool player: (life.minutes ?? 0) > 0
    Note { visible: !root.player; good: true; title: Tr.t("reNone"); text: Tr.t("reNoneText") }
    Segments { visible: root.player; name: Tr.t("reTitle"); values: [false, true]; current: root.ever; label: value => value ? Tr.t("reEver") : String(recap.year); onPicked: value => root.ever = value }

    // The hours of the year are at Steam, not here.
    TuneCard {
        visible: root.player && !root.ever && recap.state !== "ready"
        title: Tr.t("reAsk").arg(recap.year)
        Column {
            width: parent.width
            topPadding: 6
            bottomPadding: 8
            spacing: 14
            Text { width: parent.width; text: Tr.t(["private", "none", "failed"].includes(recap.state) ? "reAsk-" + recap.state : "reAskText").arg(recap.year); color: theme.colors.textMuted; font.pixelSize: 14; lineHeight: 1.2; wrapMode: Text.WordWrap }
            Flow {
                width: parent.width
                spacing: 10
                PushButton { visible: recap.state !== "" && recap.state !== "loading"; text: Tr.t("reOpen"); onClicked: Qt.openUrlExternally("https://store.steampowered.com/replay") }
                PushButton { kind: recap.state === "" || recap.state === "loading" ? "primary" : "soft"; enabled: recap.state !== "loading"; text: Tr.t(recap.state === "loading" ? "reAsking" : recap.state === "" ? "reGet" : "tplAgain"); onClicked: recap.ask(gaming.games) }
            }
        }
    }

    Rectangle {
        id: poster
        // Everything follows the width: the picture that is saved is the same in any window.
        readonly property real unit: width / 960
        visible: root.some
        width: Math.min(parent.width, 1100)
        height: Math.round(width * 9 / 16)
        radius: 0
        clip: true
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "#0b0a1e" }
            GradientStop { position: 0.55; color: "#3a1c8f" }
            GradientStop { position: 1; color: "#e8437f" }
        }
        // The black hole of NihilityOS, larger than the picture.
        Repeater {
            model: 4
            Rectangle {
                required property int index
                width: (340 + index * 150) * poster.unit
                height: width
                radius: width / 2
                x: 700 * poster.unit - width / 2
                y: 250 * poster.unit - height / 2
                color: index === 0 ? "#660b0a1e" : "transparent"
                border.width: (index === 0 ? 5 : 2) * poster.unit
                border.color: Qt.rgba(1, 1, 1, 0.3 - index * 0.07)
            }
        }

        Column {
            x: 44 * poster.unit
            y: 38 * poster.unit
            width: 430 * poster.unit
            spacing: 4 * poster.unit
            Text { text: root.ever ? Tr.t("rePosterEver") : Tr.t("rePoster").arg(recap.year); color: "white"; font.pixelSize: 26 * poster.unit; font.weight: Font.DemiBold }
            Text { text: root.hours((root.year.minutes ?? 0) * root.climb); color: "#ff8fb4"; font.pixelSize: 88 * poster.unit; font.weight: Font.Black; topPadding: 6 * poster.unit }
            Text { width: parent.width; text: root.ever ? Tr.t("reHoursEver").arg(root.number((root.year.minutes ?? 0) / 1440)) : Tr.t("reHours").arg(root.number((root.year.minutes ?? 0) / 1440)).arg(recap.year); color: "#e0ffffff"; font.pixelSize: 18 * poster.unit; wrapMode: Text.WordWrap }
        }
        Column {
            x: 44 * poster.unit
            y: 318 * poster.unit
            width: 400 * poster.unit
            spacing: 14 * poster.unit
            Fact { width: parent.width; unit: poster.unit; value: root.some ? Tr.t("reStyle-" + root.year.title) : ""; text: root.some ? Tr.t("reStyleText-" + root.year.title).replace("%1", Math.round(root.year.share * 100)) : "" }
            Row {
                spacing: 24 * poster.unit
                Fact { width: 216 * poster.unit; unit: poster.unit; visible: root.ever || root.year.streak > 1; value: root.ever ? root.hours((root.year.recent ?? 0) * root.climb) : root.number((root.year.streak ?? 0) * root.climb); text: Tr.t(root.ever ? "reRecent" : "reStreak") }
                Fact { width: 170 * poster.unit; unit: poster.unit; value: root.number((root.year.count ?? 0) * root.climb); text: root.ever ? Tr.t(root.year.count > 1 ? "reCountMany" : "reCount") : Tr.t(root.year.count > 1 ? "reCountYearMany" : "reCountYear").arg(recap.year) }
            }
        }
        Place { visible: !!root.year.top?.[0]; x: 500 * poster.unit; y: 60 * poster.unit; width: 416 * poster.unit; height: 194 * poster.unit; unit: poster.unit; game: root.year.top?.[0] ?? ({}); rank: 1 }
        Place { visible: !!root.year.top?.[1]; x: 500 * poster.unit; y: 300 * poster.unit; width: 200 * poster.unit; height: 94 * poster.unit; unit: poster.unit; game: root.year.top?.[1] ?? ({}); rank: 2 }
        Place { visible: !!root.year.top?.[2]; x: 716 * poster.unit; y: 300 * poster.unit; width: 200 * poster.unit; height: 94 * poster.unit; unit: poster.unit; game: root.year.top?.[2] ?? ({}); rank: 3 }
        Row {
            anchors { right: parent.right; bottom: parent.bottom; margins: 34 * poster.unit; rightMargin: 44 * poster.unit }
            spacing: 10 * poster.unit
            Image { width: 30 * poster.unit; height: width; source: "data/nihility-gaming-app.svg"; sourceSize: Qt.size(96, 96); anchors.verticalCenter: parent.verticalCenter }
            Text { anchors.verticalCenter: parent.verticalCenter; text: "NihilityOS"; color: "white"; font.pixelSize: 17 * poster.unit; font.weight: Font.Bold }
        }
    }

    Row {
        visible: root.some
        spacing: 10
        PushButton { text: Tr.t("reSave"); onClicked: root.save() }
        PushButton { visible: root.saved !== ""; kind: "soft"; text: Tr.t("reFolder"); onClicked: storage.open(root.saved) }
    }
    Note { visible: root.saved !== ""; good: true; title: Tr.t("reSaved"); text: root.saved }
    Note { visible: root.failed; text: Tr.t("reFailed") }
    Text { visible: root.some; width: parent.width; text: Tr.t(root.ever ? "reHonestEver" : "reHonest"); color: theme.quiet; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap }
}
