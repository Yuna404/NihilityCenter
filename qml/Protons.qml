import QtQuick
import QtQuick.Controls.Basic

// The Protons to download: the one of NihilityOS first, two good ones, then the others behind a line.
TunePage {
    id: root
    title: Tr.t("protons")
    text: Tr.t("protonsText")
    compositing: false
    cards: true
    ready: true
    property bool others: false
    Component.onCompleted: protons.load(["first", "good"])
    // Steam can have been started for the first time meanwhile.
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) protons.load(root.others ? ["first", "good", "other"] : ["first", "good"]); } }

    function at(place) { return protons.families.map((family, index) => index).filter(index => protons.families[index].place === place); }
    readonly property var places: ({ first: at("first"), good: at("good"), other: at("other") })

    Note { visible: !protons.steam; title: Tr.t("prNoSteam"); text: Tr.t("prNoSteamText") }

    Note { visible: protons.steam && protons.twintail; good: true; text: Tr.t("prTwintail") }

    // The model is only the numbers, so an opened card stays open when the list changes.
    Repeater { model: root.places.first.length; ProtonCard { required property int index; first: true; family: protons.families[root.places.first[index]]; onRemoveAsked: folder => sheet.ask(folder) } }
    Repeater { model: root.places.good.length; ProtonCard { required property int index; family: protons.families[root.places.good[index]]; onRemoveAsked: folder => sheet.ask(folder) } }

    Rectangle {
        width: parent.width
        height: more.height + (root.others ? inside.implicitHeight + 28 : 0)
        radius: 16
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
        clip: true
        Behavior on height { NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
        AbstractButton {
            id: more
            width: parent.width
            height: 60
            text: Tr.t("prOthers")
            onClicked: { root.others = !root.others; if (root.others) protons.load(["other"]); }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            background: Rectangle { radius: 16; color: more.hovered ? theme.colors.surfaceHover : "transparent"; border.width: more.visualFocus ? 2 : 0; border.color: theme.colors.accent; Behavior on color { ColorAnimation { duration: Motion.quick } } }
            contentItem: Item {
                Icon { id: arrow; x: 20; width: 16; height: 16; anchors.verticalCenter: parent.verticalCenter; name: "back"; color: theme.quiet; rotation: root.others ? 90 : 270; Behavior on rotation { NumberAnimation { duration: Motion.quick } } }
                Text { id: title; anchors { left: arrow.right; leftMargin: 16; verticalCenter: parent.verticalCenter } text: more.text; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                Text { anchors { left: title.right; leftMargin: 14; right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter } text: Tr.t("prOthersAside"); color: theme.quiet; font.pixelSize: 13; elide: Text.ElideRight }
            }
        }
        Column {
            id: inside
            visible: root.others
            anchors { left: parent.left; right: parent.right; top: more.bottom; topMargin: 8; leftMargin: 20; rightMargin: 20 }
            spacing: 12
            Note { text: Tr.t("prOthersText") }
            Repeater { model: root.places.other.length; ProtonCard { required property int index; plain: true; family: protons.families[root.places.other[index]]; onRemoveAsked: folder => sheet.ask(folder) } }
        }
    }

    Sheet {
        id: sheet
        property string folder: ""
        property int users: 0
        function ask(name) { folder = name; users = protons.users(name); open(); }
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("prRemoveSure"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: sheet.folder; color: theme.colors.text; font.pixelSize: 14; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
            Text { width: parent.width; text: sheet.users > 0 ? Tr.t(sheet.users > 1 ? "prUsers" : "prUser").arg(sheet.users) : Tr.t("prNoUser"); color: sheet.users > 0 ? theme.colors.warning : theme.colors.textMuted; font.pixelSize: 14; lineHeight: 1.12; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sheet.close() }
                PushButton { kind: "danger"; text: Tr.t("prRemove"); onClicked: { protons.remove(sheet.folder); sheet.close(); } }
            }
        }
    }
}
