import QtQuick

// Where an application comes from, and what will happen to it.
Row {
    id: root

    property var app: ({})
    property bool sources: true
    readonly property string status: Window.window ? Window.window.statusOf(app, store.revision) : ""

    spacing: 6

    Badge { visible: root.sources && !!root.app.attribute; text: "Nix"; tone: theme.colors.accent; fill: theme.colors.accentSoft }
    Badge { visible: root.sources && !!root.app.flatpak && !store.flathubProblem; text: "Flathub"; tone: theme.colors.second; fill: theme.colors.secondSoft }
    Badge {
        // The last one gets shorter when the card is too narrow.
        width: Math.min(implicitWidth, root.width - x)
        visible: root.status !== ""
        text: root.status === "installed" ? (Tr.french ? "Installée" : "Installed") : Tr.t(root.status === "system" ? "inConfig" : root.status)
        tone: root.status === "adding" ? theme.colors.warning : root.status === "removing" ? theme.colors.danger : theme.colors.textMuted
        fill: root.status === "adding" ? theme.colors.warningSoft : root.status === "removing" ? theme.colors.dangerSoft : theme.colors.surfaceAlt
    }
}
