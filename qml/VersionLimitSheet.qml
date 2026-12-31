import QtQuick
import QtQuick.Controls.Basic

// Says what leaves before a new limit: nothing brings it back.
Sheet {
    id: root

    property int count: 0
    property var gone: []
    property bool agreed: false

    function ask(number) {
        count = number;
        gone = storage.beyond(number);
        agree.checked = false;
        open();
    }
    // Once it is closed: the window of the password needs the keyboard.
    onClosed: {
        if (agreed)
            store.keep(count, gone);
        agreed = false;
    }

    contentItem: Column {
        spacing: 14
        Text { width: parent.width; text: root.count > 0 ? Tr.t("keepSure").arg(root.count) : Tr.t("keepSureAll"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
        Text { width: parent.width; text: Tr.t(root.count > 0 ? "keepText" : "keepTextAll"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Text { visible: root.gone.length > 0; width: parent.width; text: Tr.t("keepGone").arg(root.gone.map(number => Tr.t("versionNumber").arg(number)).join(", ")); color: theme.colors.danger; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Check { id: agree; visible: root.count > 0; width: parent.width; text: Tr.t("sure-generationsAgree") }
        Row {
            anchors.right: parent.right
            spacing: 10
            PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: root.close() }
            PushButton {
                readonly property bool waits: root.gone.length > 0 && storage.measuring
                kind: root.gone.length > 0 ? "danger" : "primary"
                enabled: !waits && store.state === "idle" && store.pendingCount === 0 && (root.count === 0 || agree.checked)
                text: Tr.t(waits ? "measuring" : "keepGo")
                onClicked: { root.agreed = true; root.close(); }
            }
        }
    }
}
