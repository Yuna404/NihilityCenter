import QtQuick

// A flake found by the search, not installed yet. The card comes first, its picture when the web answers.
Rectangle {
    id: root

    required property var result // project, description and stars
    readonly property bool mine: { store.revision; return store.flakes.some(key => key.toLowerCase().startsWith("flake:github:" + result.project.toLowerCase() + "/")); }
    readonly property var words: result.project.split("/")
    signal opened()

    implicitHeight: 154
    radius: 14
    color: theme.card
    border.width: 1
    border.color: theme.colors.border

    AppIcon { id: icon; x: 16; y: 16; width: 56; height: 56; source: { pictures.revision; return pictures.find(root.result.project, "default", "", "", ""); } kind: "flake" }
    Column {
        anchors { left: icon.right; leftMargin: 14; right: parent.right; rightMargin: 14; verticalCenter: icon.verticalCenter }
        spacing: 4
        Text { width: parent.width; text: root.words[/^(nix|nixos|nixpkgs|flakes?)$/i.test(root.words[1]) ? 0 : 1]; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
        Text { id: about; width: parent.width; text: root.result.description || root.result.project; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
        Row {
            id: badges
            width: parent.width
            topPadding: 2
            spacing: 6
            Badge { text: "★ " + root.result.stars.toLocaleString(Qt.locale(), "f", 0); tone: theme.colors.accent; fill: theme.colors.accentSoft }
            Badge { visible: root.mine; text: Tr.french ? "Installé" : "Installed" }
            // Who made it: the name alone does not say it.
            Badge { width: Math.max(0, Math.min(implicitWidth, badges.width - x)); visible: badges.width - x > 40; text: root.words[0] }
        }
    }
    HoverHandler { id: over }
    Hint { shown: over.hovered && about.truncated; text: about.text }
    PushButton {
        anchors { left: parent.left; right: parent.right; margins: 16; bottom: parent.bottom; bottomMargin: 16 }
        kind: "soft"
        text: Tr.t("flakeOpen")
        onClicked: root.opened()
    }
}
