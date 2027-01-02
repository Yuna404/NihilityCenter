import QtQuick
import QtQuick.Controls.Basic

// The first start: adds Nihility Center to a NixOS configuration, after showing every line.
Rectangle {
    id: root

    readonly property bool ready: !wizard.busy && wizard.problem === "" && wizard.host !== ""
    color: Qt.alpha(theme.colors.window, 1 - theme.transparency)

    component Title: Text {
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        color: theme.colors.text
        font.pixelSize: 15
        font.weight: Font.DemiBold
    }
    component Card: Rectangle {
        default property alias content: inside.data
        width: parent.width
        height: inside.implicitHeight + 32
        radius: 14
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
        Column { id: inside; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 } spacing: 10 }
    }
    component Paragraph: Text {
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        width: parent.width
        color: theme.colors.textMuted
        font.pixelSize: 13
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }
    // Lines to copy.
    component Snippet: Rectangle {
        id: snippet
        property string text
        width: parent.width
        height: Math.max(code.implicitHeight + 24, 52)
        radius: 10
        color: theme.colors.sidebar
        TextEdit {
            id: code
            ContextMenu.onRequested: place => EditMenu.show(code, place)
            anchors { left: parent.left; right: copyButton.left; verticalCenter: parent.verticalCenter; leftMargin: 14; rightMargin: 10 }
            text: snippet.text
            readOnly: true
            selectByMouse: true
            color: theme.colors.text
            selectionColor: theme.colors.accent
            selectedTextColor: theme.colors.onAccent
            font.family: "monospace"
            font.pixelSize: 12
            wrapMode: Text.WrapAnywhere
            textFormat: TextEdit.PlainText
        }
        PushButton {
            id: copyButton
            property bool copied: false
            anchors { right: parent.right; rightMargin: 7; top: parent.top; topMargin: 7 }
            kind: "soft"
            text: Tr.t(copied ? "copied" : "copy")
            onClicked: { wizard.copy(snippet.text); copied = true; reset.restart(); }
            Timer { id: reset; interval: 1500; onTriggered: copyButton.copied = false }
        }
    }

    Loader {
        id: dialog
        active: false
        source: "FolderPicker.qml"
        onLoaded: item.open()
        Connections {
            target: dialog.item
            ignoreUnknownSignals: true
            function onPicked(folder) { dialog.active = false; wizard.choose(folder); }
            function onClosed() { dialog.active = false; }
        }
    }

    Flickable {
        id: scroll
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: bar.top }
        contentHeight: page.implicitHeight + 64
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        Column {
            id: page
            y: 32
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(760, scroll.width - 64)
            spacing: 14

            Item {
                width: parent.width
                height: 112
                Column {
                    anchors { left: parent.left; right: face.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    spacing: 8
                    Text { width: parent.width; text: Tr.t("welcome"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold; wrapMode: Text.WordWrap }
                    Text { width: parent.width; text: Tr.t("welcomeText"); color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }
                }
                Image { id: face; anchors { right: parent.right; bottom: parent.bottom } height: 112; width: 112; fillMode: Image.PreserveAspectFit; source: "data/acheron.png"; sourceSize.height: 224 }
            }

            // ---- Folder ---- //
            Card {
                Title { text: Tr.t("yourConfig") }
                Repeater {
                    model: wizard.folders
                    AbstractButton {
                        id: choice
                        required property var modelData
                        readonly property bool active: wizard.folder === modelData
                        width: parent.width
                        height: 42
                        Accessible.name: modelData
                        onClicked: if (!active) wizard.choose(modelData)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: 10
                            color: choice.active ? theme.colors.accentSoft : choice.hovered ? theme.colors.surfaceHover : "transparent"
                            border.width: choice.visualFocus ? 2 : 0
                            border.color: theme.colors.accent
                            Behavior on color { ColorAnimation { duration: Motion.quick } }
                            Ripple { control: choice; radius: parent.radius }
                        }
                        contentItem: Item {
                            Rectangle {
                                x: 12
                                anchors.verticalCenter: parent.verticalCenter
                                width: 16; height: 16; radius: 8
                                color: "transparent"
                                border.width: 2
                                border.color: choice.active ? theme.colors.accent : theme.colors.textMuted
                                Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: theme.colors.accent; visible: choice.active }
                            }
                            Text { x: 40; width: parent.width - 52; anchors.verticalCenter: parent.verticalCenter; text: choice.modelData; color: theme.colors.text; font.pixelSize: 14; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                        }
                    }
                }
                Paragraph { visible: wizard.folders.length === 0; text: Tr.t("noFolder") }
                Row {
                    spacing: 10
                    PushButton { kind: "soft"; text: Tr.t("chooseFolder"); onClicked: dialog.active = true }
                    PushButton { kind: "soft"; text: Tr.t("searchAgain"); onClicked: wizard.scan() }
                }
            }

            // ---- Computer ---- //
            Card {
                visible: wizard.hosts.length > 1
                Title { text: Tr.t("yourComputer") }
                Paragraph { text: Tr.t("yourComputerText") }
                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: wizard.hosts
                        PushButton { required property var modelData; kind: wizard.host === modelData ? "primary" : "soft"; text: modelData; onClicked: wizard.chooseHost(modelData) }
                    }
                }
            }

            Paragraph { visible: wizard.busy; text: Tr.t("reading"); color: theme.quiet; horizontalAlignment: Text.AlignHCenter }

            // ---- Problem ---- //
            Card {
                visible: wizard.problem !== "" && !(wizard.problem === "no-config" && wizard.folders.length === 0)
                Title { width: parent.width; wrapMode: Text.WordWrap; text: Tr.t("setup-" + wizard.problem); color: theme.colors.warning }
                Paragraph { text: Tr.t("setup-" + wizard.problem + "Text") }
                Snippet { visible: wizard.problem === "read-only"; text: wizard.moveCommands }
                Paragraph { visible: wizard.problem === "read-only"; text: Tr.t("setup-read-onlyAfter") }
                Snippet { visible: wizard.problem === "unreadable" && wizard.message !== ""; text: wizard.message }
                Paragraph { visible: wizard.problem === "manual"; text: Tr.t("manualInput") }
                Snippet { visible: wizard.problem === "manual"; text: wizard.manualInput }
                Paragraph { visible: wizard.problem === "manual"; text: Tr.t("manualModules") }
                Snippet { visible: wizard.problem === "manual"; text: wizard.manualModules }
                Paragraph { visible: wizard.problem === "manual"; text: Tr.t("manualFile") }
                PushButton { visible: ["manual", "unreadable"].includes(wizard.problem); text: Tr.t("checkAgain"); onClicked: wizard.choose(wizard.folder) }
            }

            // ---- Preview ---- //
            Text { visible: root.ready; topPadding: 6; width: parent.width; text: Tr.t(wizard.preview.length > 0 ? "whatChanges" : "nothingToAdd"); color: theme.colors.text; font.pixelSize: 17; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Repeater {
                model: root.ready ? wizard.preview : []
                Card {
                    id: file
                    required property var modelData
                    Row {
                        spacing: 10
                        Title { text: file.modelData.name }
                        Badge { anchors.verticalCenter: parent.verticalCenter; text: Tr.t(file.modelData.created ? "newFile" : "changedFile"); tone: theme.colors.second; fill: theme.colors.secondSoft }
                    }
                    Rectangle {
                        width: parent.width
                        height: lines.implicitHeight + 16
                        radius: 10
                        color: theme.colors.sidebar
                        clip: true
                        Column {
                            id: lines
                            y: 8
                            width: parent.width
                            Repeater {
                                model: file.modelData.rows
                                Rectangle {
                                    id: row
                                    required property var modelData
                                    readonly property bool added: modelData.kind === "add"
                                    readonly property bool removed: modelData.kind === "remove"
                                    width: parent.width
                                    height: Math.max(18, content.implicitHeight + 3)
                                    color: added ? theme.colors.secondSoft : removed ? theme.colors.dangerSoft : "transparent"
                                    Text { x: 12; y: 1; text: row.added ? "+" : row.removed ? "−" : ""; color: row.added ? theme.colors.second : theme.colors.danger; font.family: "monospace"; font.pixelSize: 12 }
                                    Text { id: content; x: 30; y: 1; width: parent.width - 42; text: row.modelData.text; color: row.added || row.removed ? theme.colors.text : theme.colors.textMuted; font.family: "monospace"; font.pixelSize: 12; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
                                }
                            }
                        }
                    }
                }
            }
            Text { visible: root.ready; width: parent.width; text: Tr.t("setupSafety"); color: theme.quiet; font.pixelSize: 13; wrapMode: Text.WordWrap }
        }
    }

    Rectangle {
        id: bar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 66
        color: theme.card
        SettingsMenu { x: 16; anchors.verticalCenter: parent.verticalCenter }
        PushButton {
            anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
            text: Tr.t("addAndInstall")
            enabled: root.ready && store.state === "idle"
            onClicked: wizard.install()
        }
    }
}
