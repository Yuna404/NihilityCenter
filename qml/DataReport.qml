import QtQuick

// What the removal of an application deleted in the home folder.
Text {
    visible: text !== ""
    text: leftovers.erasing ? Tr.t("dataErasing")
        : [leftovers.freed > 0 ? Tr.t("dataGone").arg(Tr.size(leftovers.freed)) : "", leftovers.kept.length > 0 ? Tr.t("dataKept") + "\n" + leftovers.kept.join("\n") : ""].filter(part => part).join("\n")
    color: leftovers.kept.length > 0 ? theme.colors.warning : theme.quiet
    font.pixelSize: 14
    lineHeight: 1.15
    wrapMode: Text.Wrap
    textFormat: Text.PlainText
}
