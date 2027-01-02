import QtQuick
import QtQuick.Controls.Basic

// Applications in one file, from this computer or from a link.
Flickable {
    id: root

    readonly property bool busy: ["downloading", "installing"].includes(appimages.state)

    function add() {
        appimages.addLink(link.text);
        if (busy)
            link.clear();
    }

    clip: true
    contentHeight: content.implicitHeight + 24
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }
    Component.onDestruction: { appimages.acknowledge(); leftovers.acknowledge(); }

    RemoveApp { id: removal }
    // Not in the row: it disappears with its application, before the data does.
    function ask(id, name) {
        removal.ask("appimage:" + id, name, "", paths => { appimages.remove(id); leftovers.erase(paths); });
    }

    Loader {
        id: picker
        active: false
        source: active ? "FilePicker.qml" : ""
        onLoaded: item.open()
        Connections {
            target: picker.item
            function onPicked(file) { appimages.addFile(file); picker.active = false; }
            function onClosed() { picker.active = false; }
        }
    }

    Column {
        id: content
        width: root.width - 12
        spacing: 22

        Column {
            width: parent.width
            spacing: 6
            Text { text: "AppImages"; color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
            Text { width: parent.width; text: Tr.t("appimagesText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        }

        // ---- Add ---- //
        Rectangle {
            width: parent.width
            height: box.implicitHeight + 40
            radius: 14
            color: drop.containsDrag ? theme.cardHover : theme.card
            border.width: 1
            border.color: drop.containsDrag ? theme.colors.accent : theme.colors.border
            Behavior on color { ColorAnimation { duration: Motion.quick } }
            Behavior on height { NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
            clip: true

            DropArea {
                id: drop
                anchors.fill: parent
                enabled: !root.busy
                keys: ["text/uri-list"]
                onDropped: event => {
                    if (!event.hasUrls)
                        return;
                    const address = event.urls[0].toString();
                    if (address.startsWith("file:"))
                        appimages.addFile(event.urls[0]);
                    else
                        appimages.addLink(address);
                    event.accept(Qt.CopyAction);
                }
            }

            Column {
                id: box
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                spacing: 14

                Flow {
                    width: parent.width
                    spacing: 10
                    TextField {
                        id: link
                        ContextMenu.menu: null
                        ContextMenu.onRequested: place => EditMenu.show(link, place)
                        width: parent.width >= 560 ? parent.width - install.width - choose.width - 20 : parent.width
                        height: 40
                        leftPadding: 18
                        rightPadding: 18
                        enabled: !root.busy
                        placeholderText: Tr.t("appimageLink")
                        Accessible.name: placeholderText
                        placeholderTextColor: theme.colors.textMuted
                        color: theme.colors.text
                        selectionColor: theme.colors.accent
                        selectedTextColor: theme.colors.onAccent
                        font.pixelSize: 14
                        inputMethodHints: Qt.ImhUrlCharactersOnly
                        onAccepted: root.add()
                        background: Rectangle {
                            radius: height / 2
                            color: theme.colors.window
                            border.width: 1
                            border.color: link.activeFocus ? theme.colors.accent : theme.colors.border
                            Behavior on border.color { ColorAnimation { duration: Motion.quick } }
                        }
                    }
                    PushButton { id: install; height: 40; text: Tr.t("install"); enabled: !root.busy && link.text.trim() !== ""; onClicked: root.add() }
                    PushButton { id: choose; height: 40; kind: "soft"; text: Tr.t("appimageFile"); enabled: !root.busy; onClicked: picker.active = true }
                }
                Text { width: parent.width; text: Tr.t("appimagesCare") + " " + Tr.t("appimageDrop"); color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap }

                // ---- Progress ---- //
                Item {
                    visible: appimages.state !== "idle"
                    width: parent.width
                    height: Math.max(status.implicitHeight, 38)
                    Column {
                        id: status
                        anchors { left: parent.left; right: action.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                        spacing: 8
                        Text {
                            width: parent.width
                            text: appimages.state === "failed" ? Tr.t("ai-" + appimages.problem)
                                : appimages.state === "done" || appimages.state === "current" ? appimages.subject + "  ·  " + Tr.t("ai-" + appimages.state)
                                : Tr.t("ai-" + appimages.state) + "  ·  " + appimages.subject + (appimages.progress >= 0 ? "  ·  " + Math.floor(appimages.progress * 100) + " %" : "")
                            color: appimages.state === "failed" ? theme.colors.danger : theme.colors.text
                            font.pixelSize: 13
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                        }
                        Rectangle {
                            id: track
                            visible: root.busy
                            width: parent.width
                            height: 6
                            radius: 3
                            clip: true
                            color: theme.colors.surfaceAlt
                            Rectangle { visible: appimages.progress >= 0; width: parent.width * Math.max(0, appimages.progress); height: parent.height; radius: 3; color: theme.colors.accent }
                            Rectangle {
                                id: runner
                                visible: appimages.progress < 0
                                width: parent.width * 0.3
                                height: parent.height
                                radius: 3
                                color: theme.colors.accent
                                XAnimator on x { running: root.busy && appimages.progress < 0; loops: Animation.Infinite; from: -runner.width; to: track.width; duration: 2200; easing.type: Easing.InOutSine }
                            }
                        }
                    }
                    PushButton {
                        id: action
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        kind: "soft"
                        text: Tr.t(root.busy ? "cancel" : "close")
                        onClicked: root.busy ? appimages.cancel() : appimages.acknowledge()
                    }
                }
            }
        }

        DataReport { width: parent.width }

        // ---- List ---- //
        Text { visible: appimages.items.length === 0; text: Tr.t("appimageNone"); color: theme.quiet; font.pixelSize: 14 }
        Column {
            width: parent.width
            spacing: 10
            Repeater {
                model: appimages.items
                Rectangle {
                    id: row
                    required property var modelData
                    // The exact file is gone from the site: only a newer one can be taken.
                    readonly property bool lost: ["changed", "not-found", "not-appimage", "address"].includes(modelData.problem ?? "")
                    readonly property bool exact: modelData.missing && !!modelData.sha256 && !lost
                    width: parent.width
                    height: 74
                    radius: 14
                    color: theme.card
                    border.width: 1
                    border.color: theme.colors.border

                    AppIcon { id: icon; x: 16; anchors.verticalCenter: parent.verticalCenter; width: 44; height: 44; opacity: row.modelData.missing ? 0.5 : 1; source: row.modelData.icon ?? "" }
                    Column {
                        anchors { left: icon.right; leftMargin: 14; right: buttons.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                        spacing: 3
                        Text { width: parent.width; text: row.modelData.name + (row.modelData.version ? "  " + row.modelData.version : ""); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                        Text {
                            width: parent.width
                            visible: text !== ""
                            text: row.modelData.missing && row.modelData.problem ? Tr.t("ai-" + row.modelData.problem) : row.modelData.missing ? Tr.t(row.modelData.link ? "appimageMissing" : "appimageMissingFile") : row.modelData.summary ?? ""
                            color: row.modelData.missing ? theme.colors.warning : theme.colors.textMuted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                        }
                    }
                    Row {
                        id: buttons
                        anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
                        spacing: 8
                        PushButton { visible: !row.modelData.missing; text: Tr.t("openApp"); onClicked: appimages.open(row.modelData.id) }
                        PushButton {
                            visible: !!row.modelData.link
                            kind: row.modelData.missing ? "primary" : "soft"
                            text: Tr.t(row.modelData.missing && !row.lost ? "download" : "update")
                            enabled: !root.busy
                            onClicked: row.exact ? appimages.restore(row.modelData.id) : appimages.update(row.modelData.id)
                        }
                        PushButton {
                            kind: row.modelData.missing ? "soft" : "danger"
                            text: Tr.t(row.modelData.missing ? "forget" : "remove")
                            enabled: !root.busy
                            onClicked: {
                                const id = row.modelData.id;
                                if (row.modelData.missing)
                                    appimages.remove(id);
                                else
                                    root.ask(id, row.modelData.name);
                            }
                        }
                    }
                }
            }
        }
    }
}
