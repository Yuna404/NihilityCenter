import QtQuick
import QtQuick.Controls.Basic

// The gear: the theme, the transparency of the background, the language, and Flatpak in Nihility Store.
AbstractButton {
    id: root

    signal themePicked(string id)
    signal serviceAsked(string id)
    signal flatpakRemoveAsked()

    implicitWidth: 34
    implicitHeight: 34
    Accessible.name: Tr.t("settings")
    onClicked: menu.opened ? menu.close() : menu.open()
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    background: Rectangle {
        radius: height / 2
        color: root.hovered || menu.opened ? theme.colors.surface : "transparent"
        border.width: root.visualFocus ? 2 : 0
        border.color: theme.colors.accent
        Behavior on color { ColorAnimation { duration: Motion.quick } }
        Ripple { control: root; radius: parent.radius }
    }
    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: "gear"
            color: root.hovered || menu.opened ? theme.colors.text : theme.quiet
            rotation: menu.opened ? 45 : 0
            Behavior on rotation { NumberAnimation { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } }
        }
    }

    Panel {
        id: menu
        x: 12 - root.x
        width: 288
        padding: 16

        contentItem: Column {
            spacing: 10

            Text { text: Tr.t("theme"); color: theme.colors.text; font.pixelSize: 13; font.weight: Font.Medium }
            ThemePicker { width: parent.width; onPicked: id => root.themePicked(id) }

            Item {
                width: parent.width
                height: 24
                Text { anchors.bottom: parent.bottom; text: Tr.t("transparency"); color: theme.colors.text; font.pixelSize: 13; font.weight: Font.Medium }
                Text { anchors { right: parent.right; bottom: parent.bottom } text: Math.round(theme.transparency * 100) + " %"; color: theme.colors.textMuted; font.pixelSize: 13 }
            }
            Slider {
                id: slider
                width: parent.width
                height: 24
                padding: 0
                to: theme.maxTransparency
                stepSize: 0.05
                snapMode: Slider.SnapAlways
                value: theme.transparency
                Accessible.name: Tr.t("transparency")
                onMoved: {
                    theme.transparency = value;
                    if (!pressed)
                        theme.save();
                }
                onPressedChanged: if (!pressed) theme.save()
                HoverHandler { cursorShape: Qt.PointingHandCursor }

                background: Rectangle {
                    y: (slider.height - height) / 2
                    width: slider.width
                    height: 6
                    radius: 3
                    color: theme.colors.surfaceAlt
                    Rectangle { width: slider.handle.x + slider.handle.width / 2; height: parent.height; radius: 3; color: theme.colors.accent }
                }
                handle: Rectangle {
                    x: slider.visualPosition * (slider.width - width)
                    y: (slider.height - height) / 2
                    width: 18
                    height: 18
                    radius: 9
                    color: theme.colors.accent
                    border.width: slider.visualFocus ? 2 : 0
                    border.color: theme.colors.text
                    scale: slider.pressed ? 1.2 : 1
                    Behavior on scale { NumberAnimation { duration: Motion.quick } }
                }
            }

            Text { topPadding: 6; text: Tr.t("language"); color: theme.colors.text; font.pixelSize: 13; font.weight: Font.Medium }
            Row {
                id: languages
                width: parent.width
                spacing: 6
                Repeater {
                    model: [["", Tr.t("automatic")], ["fr", "Français"], ["en", "English"]]
                    AbstractButton {
                        id: option
                        required property var modelData
                        readonly property bool active: theme.language === modelData[0]
                        width: (languages.width - 12) / 3
                        height: 32
                        Accessible.name: modelData[1]
                        onClicked: theme.language = modelData[0]
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: height / 2
                            color: option.active ? theme.colors.accent : option.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt
                            border.width: option.visualFocus ? 2 : 0
                            border.color: theme.colors.text
                            Behavior on color { ColorAnimation { duration: Motion.quick } }
                            Ripple { control: option; radius: parent.radius }
                        }
                        contentItem: Text {
                            text: option.modelData[1]
                            color: option.active ? theme.colors.onAccent : theme.colors.text
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            Check {
                visible: app.id === "nihility-store"
                width: parent.width
                font.pixelSize: 13
                text: Tr.t("saveOffer")
                checked: theme.offerSave
                onToggled: { theme.offerSave = checked; checked = Qt.binding(() => theme.offerSave); }
            }
            Text { visible: app.id === "nihility-center" || app.id === "nihility-store"; topPadding: 6; text: Tr.t("announceTitle"); color: theme.colors.text; font.pixelSize: 13; font.weight: Font.Medium }
            Check {
                visible: app.id === "nihility-center" && updates.available
                width: parent.width
                font.pixelSize: 13
                text: Tr.t("announce")
                checked: theme.announce
                onToggled: { theme.announce = checked; checked = Qt.binding(() => theme.announce); }
            }
            Check {
                visible: app.id === "nihility-center" || app.id === "nihility-store"
                width: parent.width
                font.pixelSize: 13
                text: Tr.t("announceFlakes")
                checked: theme.announceFlakes
                onToggled: { theme.announceFlakes = checked; checked = Qt.binding(() => theme.announceFlakes); }
            }

            Column {
                visible: app.id === "nihility-center" && updates.canPrepare
                width: parent.width
                spacing: 2
                Check {
                    width: parent.width
                    font.pixelSize: 13
                    text: Tr.t("prepare")
                    Accessible.description: Tr.t("prepareText")
                    checked: updates.prepare
                    onToggled: { updates.prepare = checked; checked = Qt.binding(() => updates.prepare); }
                }
                Text { x: 36; width: parent.width - x; text: Tr.t("prepareText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
            }

            Item {
                id: flatpak
                readonly property string status: { store.revision; return store.status("service:flatpak", ""); }
                visible: app.id === "nihility-store" && services.items.some(item => item.id === "flatpak")
                width: parent.width
                height: 44
                Column {
                    anchors { left: parent.left; right: flatpakButton.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Text { text: "Flatpak"; color: theme.colors.text; font.pixelSize: 13; font.weight: Font.Medium }
                    Text { width: parent.width; text: Tr.t(flatpak.status === "" ? "flatpakOff" : flatpak.status === "adding" ? "flatpakAdding" : flatpak.status === "removing" ? "flatpakRemoving" : flatpak.status === "system" ? "inConfig" : "flatpakOn"); color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight }
                }
                PushButton {
                    id: flatpakButton
                    visible: flatpak.status !== "system"
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    implicitHeight: 32
                    font.pixelSize: 12
                    kind: flatpak.status === "installed" ? "danger" : "soft"
                    text: Tr.t(flatpak.status === "" ? "svAdd" : flatpak.status === "installed" ? "remove" : "undo")
                    onClicked: {
                        menu.close();
                        if (flatpak.status === "")
                            root.serviceAsked("flatpak");
                        else if (flatpak.status === "installed")
                            root.flatpakRemoveAsked();
                        else
                            store.toggle("service:flatpak");
                    }
                }
            }
        }
    }
}
