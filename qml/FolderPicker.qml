import QtQuick
import QtQuick.Dialogs

// Only loaded when it is needed, the file dialogs are heavy.
FolderDialog {
    signal picked(string folder)
    signal closed()

    title: Tr.t("chooseFolder")
    onAccepted: picked(selectedFolder.toString())
    onRejected: closed()
}
