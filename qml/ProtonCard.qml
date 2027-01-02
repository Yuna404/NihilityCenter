import QtQuick
import QtQuick.Controls.Basic

// One Proton: the button takes the latest version and keeps it so. All the others are behind "Versions".
Rectangle {
    id: card

    property var family: ({})
    property bool first: false // the one that NihilityOS recommends
    property bool plain: false // one of the others: small, without a logo
    property bool open: false
    property bool more: false
    property string channel: "stable"
    property string build: "standard"
    signal removeAsked(string folder)
    signal notesAsked(var version)

    readonly property var versions: family.versions ?? []
    readonly property bool channels: versions.some(version => version.preview)
    readonly property var builds: ["standard", "v2", "v3", "v4", "wow64"].filter(kind => (kind[0] !== "v" || kind === "v2" || kind === "v3" && protons.recent) && inChannel.some(version => file(version, kind)))
    readonly property var inChannel: versions.filter(version => version.preview === (channel === "nightly"))
    readonly property var shown: inChannel.filter(version => file(version, build))
    // The version of the big button, in the channel and the build that are chosen.
    readonly property var newest: shown.find(version => !version.warned) ?? null
    readonly property var followed: (family.follows ?? []).find(one => one.channel === channel && one.build === build) ?? null
    readonly property bool here: followed ? !followed.late : newest !== null && !!file(newest, build)?.folder
    readonly property string kindName: (channel === "nightly" ? "  ·  " + Tr.t("prChannel-nightly") : "") + (build !== "standard" ? "  ·  " + Tr.t("prBuild-" + build) : "")
    readonly property bool older: !here && (followed !== null || versions.some(version => version.builds.some(one => one.folder)) || (family.own ?? []).length > 0)
    readonly property bool mine: protons.owner === family.id && protons.state !== "idle"
    readonly property bool working: ["downloading", "unpacking"].includes(protons.state)
    readonly property real mark: first ? 84 : plain ? 0 : 60

    function file(version, kind) { return version.builds.find(one => one.build === kind); }
    // The card opens on the one that is already followed.
    Component.onCompleted: if (family.follows?.length > 0) { channel = family.follows[0].channel; build = family.follows[0].build; }
    onBuildsChanged: if (builds.length > 0 && !builds.includes(build)) build = builds[0]

    width: parent?.width ?? 0
    height: all.implicitHeight + (first ? 48 : 36)
    radius: 16
    color: first ? Qt.tint(theme.card, Qt.alpha(theme.colors.accent, 0.07)) : plain ? Qt.alpha(theme.colors.window, theme.card.a) : theme.card
    border.width: first ? 2 : 1
    border.color: first ? Qt.alpha(theme.colors.accent, 0.6) : theme.colors.border

    component Mini: PushButton { implicitHeight: 32; leftPadding: 14; rightPadding: 14; font.pixelSize: 13 }

    Column {
        id: all
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: card.first ? 24 : 18; leftMargin: card.first ? 26 : 20; rightMargin: card.first ? 26 : 20 }
        spacing: 16

        Item {
            id: head
            readonly property bool narrow: width < 620
            width: parent.width
            height: Math.max(card.mark, words.implicitHeight + (narrow ? buttons.height + 12 : 0))
            Logo { id: logo; visible: !card.plain; width: card.mark; height: card.mark; anchors.verticalCenter: parent.verticalCenter; name: card.family.id ?? "" }
            Column {
                id: words
                x: card.plain ? 0 : card.mark + 22
                y: head.narrow ? 0 : (parent.height - height) / 2
                width: parent.width - x - (head.narrow ? 0 : buttons.width + 20)
                spacing: 5
                Badge { visible: card.first; text: Tr.t("prBest"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
                Text { width: parent.width; text: Tr.t("pr-" + card.family.id); color: theme.colors.text; font.pixelSize: card.first ? 22 : card.plain ? 15 : 17; font.weight: card.first ? Font.Bold : Font.DemiBold; wrapMode: Text.WordWrap }
                Text { width: parent.width; text: Tr.t("prText-" + card.family.id); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.12; wrapMode: Text.WordWrap }
                Text {
                    visible: text !== ""
                    width: parent.width
                    topPadding: 1
                    text: card.family.state === "loading" && !card.newest ? Tr.t("prLoading") : !card.newest ? card.followed ? Tr.t("prInstalled") + " : " + card.followed.version + card.kindName : "" : Tr.t(card.here ? card.followed ? "prFollowed" : "prHere" : card.older ? "prNewer" : "prNewest").arg(card.newest.name) + card.kindName
                    color: card.here || card.older ? theme.colors.accent : theme.quiet
                    font.pixelSize: 12
                    font.weight: card.here || card.older ? Font.DemiBold : Font.Normal
                }
            }
            Row {
                id: buttons
                x: head.narrow ? words.x : parent.width - width
                y: head.narrow ? words.height + 12 : (parent.height - height) / 2
                spacing: 10
                PushButton {
                    visible: card.newest !== null && !(card.here && card.followed)
                    enabled: protons.steam && !card.working
                    kind: card.plain ? "soft" : "primary"
                    text: Tr.t(card.followed ? "prRenew" : card.here || card.older ? "prFollow" : "prInstall")
                    Accessible.name: text + " " + Tr.t("pr-" + card.family.id)
                    onClicked: protons.follow(card.family.id, card.channel, card.build)
                }
                PushButton { visible: card.newest !== null; kind: "soft"; text: Tr.t("prNotes"); Accessible.name: text + " " + Tr.t("pr-" + card.family.id); onClicked: card.notesAsked(card.newest) }
                PushButton {
                    id: toggle
                    visible: card.versions.length > 0 || (card.family.own ?? []).length > 0
                    kind: "soft"
                    text: Tr.t("prVersions")
                    Accessible.name: text + " " + Tr.t("pr-" + card.family.id)
                    onClicked: card.open = !card.open
                    contentItem: Row {
                        spacing: 8
                        Text { text: toggle.text; font: toggle.font; color: toggle.ink; anchors.verticalCenter: parent.verticalCenter }
                        Icon { width: 13; height: 13; anchors.verticalCenter: parent.verticalCenter; name: "back"; color: toggle.ink; rotation: card.open ? 90 : 270; Behavior on rotation { NumberAnimation { duration: Motion.quick } } }
                    }
                }
            }
        }

        // What happens with this one right now, or how it ended.
        Column {
            visible: card.mine
            width: parent.width
            spacing: 10
            Item {
                visible: card.working
                width: parent.width
                height: 38
                Text { anchors.verticalCenter: parent.verticalCenter; width: parent.width - stop.width - 14; elide: Text.ElideRight; text: protons.state === "unpacking" ? Tr.t("prUnpacking") : Tr.t(protons.renewing ? "prRenewing" : "prDownloading").arg(Math.floor(protons.progress * 100)); color: theme.colors.text; font.pixelSize: 13 }
                Mini { id: stop; anchors { right: parent.right; verticalCenter: parent.verticalCenter } kind: "soft"; text: Tr.t("cancel"); onClicked: protons.cancel() }
            }
            Rectangle {
                visible: card.working
                width: parent.width
                height: 6
                radius: 3
                color: theme.colors.surfaceAlt
                Rectangle { width: parent.width * (protons.state === "unpacking" ? 1 : protons.progress); height: parent.height; radius: 3; color: theme.colors.accent }
            }
            Note { visible: protons.state === "done"; good: true; title: Tr.t(protons.renewing ? "prRenewed" : "prDone"); text: Tr.t(protons.renewing ? "prRenewedText" : "prDoneText"); Mini { kind: "soft"; text: Tr.t("prOk"); onClicked: protons.acknowledge() } }
            Note { visible: protons.state === "failed"; text: protons.problem ? Tr.t("prProblem-" + protons.problem) : ""; Mini { kind: "soft"; text: Tr.t("prOk"); onClicked: protons.acknowledge() } }
        }

        Note { visible: card.family.state === "offline"; text: Tr.t("prOffline"); Mini { kind: "soft"; text: Tr.t("tplAgain"); onClicked: protons.load([card.family.place], true) } }

        Column {
            visible: card.open
            width: parent.width
            spacing: 4
            Flow {
                visible: card.channels || card.builds.length > 1
                width: parent.width
                spacing: 12
                Segments { visible: card.channels; name: Tr.t("prChannel"); values: ["stable", "nightly"]; current: card.channel; label: value => Tr.t("prChannel-" + value); onPicked: value => { card.channel = value; card.more = false; } }
                Segments { visible: card.builds.length > 1; name: Tr.t("prBuild"); values: card.builds; current: card.build; label: value => Tr.t("prBuild-" + value); onPicked: value => card.build = value }
            }
            Text {
                visible: text !== ""
                width: parent.width
                topPadding: 6
                bottomPadding: 4
                text: (card.channel === "nightly" ? [Tr.t("prChannelText-nightly")] : []).concat(card.builds.length > 1 ? [Tr.t("prBuildText-" + card.build)] : []).join(" ")
                color: theme.quiet
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            // The one that stays on the latest version.
            Rectangle {
                visible: card.newest !== null || card.followed !== null
                width: parent.width
                height: Math.max(60, always.implicitHeight + 20)
                radius: 12
                color: theme.colors.accentSoft
                Column {
                    id: always
                    anchors { left: parent.left; leftMargin: 14; right: alwaysButtons.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    spacing: 3
                    Text { width: parent.width; text: Tr.t("prAlways") + (card.followed ? "  ·  " + card.followed.version : ""); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    Text { width: parent.width; text: Tr.t("prAlwaysText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
                }
                Row {
                    id: alwaysButtons
                    anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    spacing: 10
                    Badge { visible: card.followed !== null && !card.followed.late; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("prInstalled") }
                    Mini { visible: card.newest !== null && (card.followed === null || card.followed.late); enabled: protons.steam && !card.working; kind: "primary"; text: Tr.t(card.followed ? "prRenew" : "prInstall"); Accessible.name: text + " " + Tr.t("prAlways"); onClicked: protons.follow(card.family.id, card.channel, card.build) }
                    Mini { visible: card.followed?.removable ?? false; enabled: !card.working; kind: "danger"; text: Tr.t("prRemove"); Accessible.name: text + " " + Tr.t("prAlways"); onClicked: card.removeAsked(card.followed.folder) }
                }
            }
            Repeater {
                model: card.more ? card.shown : card.shown.slice(0, 6)
                Item {
                    id: line
                    required property var modelData
                    readonly property var one: card.file(modelData, card.build) ?? ({})
                    width: parent.width
                    height: 48
                    Rectangle { width: parent.width; height: 1; color: theme.colors.border; opacity: 0.6 }
                    Row {
                        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                        spacing: 10
                        Text { anchors.verticalCenter: parent.verticalCenter; text: line.modelData.name; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; textFormat: Text.PlainText }
                        Text { anchors.verticalCenter: parent.verticalCenter; text: line.modelData.date.toLocaleDateString(Qt.locale(), Tr.french ? "d MMM yyyy" : "MMM d, yyyy") + "  ·  " + Tr.size(line.one.size ?? 0); color: theme.quiet; font.pixelSize: 12 }
                        Badge { visible: line.modelData.tag === card.newest?.tag; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("prLast"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
                        Badge { visible: line.modelData.warned; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("prWarned"); tone: theme.colors.warning; fill: theme.colors.warningSoft }
                    }
                    Row {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        spacing: 10
                        Badge { visible: !!line.one.folder; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("prInstalled") }
                        Mini { visible: !!line.one.folder && line.one.removable; enabled: !card.working; kind: "danger"; text: Tr.t("prRemove"); Accessible.name: text + " " + line.modelData.name; onClicked: card.removeAsked(line.one.folder) }
                        Mini { visible: !line.one.folder; enabled: protons.steam && !card.working; kind: "soft"; text: Tr.t("prInstall"); Accessible.name: text + " " + line.modelData.name; onClicked: protons.install(card.family.id, line.one.file) }
                    }
                }
            }
            Mini { visible: !card.more && card.shown.length > 6; kind: "soft"; text: Tr.t("prMore").arg(card.shown.length - 6); onClicked: card.more = true }
            Text { visible: (card.family.own ?? []).length > 0; topPadding: 12; bottomPadding: 4; text: Tr.t("prOwn"); color: theme.quiet; font.pixelSize: 12; font.weight: Font.DemiBold }
            Repeater {
                model: card.family.own ?? []
                Item {
                    id: kept
                    required property var modelData
                    width: parent.width
                    height: 44
                    Text { anchors { left: parent.left; right: drop.left; rightMargin: 12; verticalCenter: parent.verticalCenter } text: kept.modelData.folder; color: theme.colors.text; font.pixelSize: 14; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                    Mini { id: drop; visible: kept.modelData.removable; anchors { right: parent.right; verticalCenter: parent.verticalCenter } enabled: !card.working; kind: "danger"; text: Tr.t("prRemove"); Accessible.name: text + " " + kept.modelData.folder; onClicked: card.removeAsked(kept.modelData.folder) }
                }
            }
        }
    }
}
