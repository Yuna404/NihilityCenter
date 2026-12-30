import QtQuick
import QtQuick.Dialogs

// Only loaded when it is needed, the file dialogs are heavy.
FileDialog {
    signal picked(url file)
    signal closed()
    property bool save: false

    fileMode: save ? FileDialog.SaveFile : FileDialog.OpenFile
    title: Tr.t("appimageFile")
    nameFilters: ["AppImage (*.AppImage *.appimage)", "* (*)"]
    onAccepted: picked(selectedFile)
    onRejected: closed()
}
