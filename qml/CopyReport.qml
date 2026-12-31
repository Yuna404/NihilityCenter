import QtQuick
import QtQuick.Controls.Basic

// Puts in the clipboard what somebody needs to help: the error, the computer, and the end of the log.
PushButton {
    id: root
    property string shown // what the person reads above
    property bool copied: false
    property bool tip: true // false where the window already writes it
    kind: "soft"
    text: Tr.t(copied ? "reportCopied" : "reportCopy")
    onClicked: { report.copy(shown); copied = true; calm.restart(); }
    Accessible.description: Tr.t("reportSafe")
    ToolTip.visible: hovered && tip
    ToolTip.text: Tr.t("reportSafe")
    ToolTip.delay: 600
    Timer { id: calm; interval: 2500; onTriggered: root.copied = false }
}
