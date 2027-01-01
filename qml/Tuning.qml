import QtQuick
import QtQuick.Controls.Basic

// The settings of one page, in groups. The compositor uses each one as soon as it is changed.
TunePage {
    id: root

    required property string page
    readonly property var items: compositor.pages[page] ?? []

    title: Tr.t(page)
    text: page ? Tr.t(page + "Text").arg(compositor.name) : ""

    // The first thing that people look for is not in the compositor.
    Note {
        visible: root.page === "look" && templates.shell !== ""
        good: true
        title: Tr.t("lookWall")
        text: Tr.t("lookWallText").arg(templates.shell === "dms" ? "DMS" : "Noctalia")
        PushButton { text: Tr.t("lookWallOpen"); onClicked: templates.openWallpapers() }
    }

    // For the computers that already have their own copy of the settings.
    Rectangle {
        visible: root.page === "look" && !compositor.blurred && !theme.hidden.includes("center-blur")
        width: parent.width
        height: advice.implicitHeight + 32
        radius: 16
        color: theme.colors.accentSoft
        Column {
            id: advice
            anchors { left: parent.left; right: choices.left; leftMargin: 20; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 3
            Text { width: parent.width; text: Tr.t("cmpBlurUs"); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("cmpBlurUsText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
        }
        Row {
            id: choices
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 10
            PushButton { kind: "soft"; text: Tr.t("cmpNo"); onClicked: theme.hide("center-blur") }
            PushButton {
                text: Tr.t("cmpYes")
                onClicked: {
                    compositor.blurUs();
                    // Nothing can be seen behind a solid window.
                    if (theme.transparency < 0.05) {
                        theme.transparency = 0.25;
                        theme.save();
                    }
                }
            }
        }
    }

    LookPreview { visible: root.page === "look" }

    Repeater {
        model: [...new Set(root.items.map(item => item.group))]
        TuneCard {
            id: card
            required property string modelData
            title: Tr.t("cmpGroup-" + modelData)
            Repeater {
                model: root.items.filter(item => item.group === card.modelData)
                Loader {
                    id: place
                    required property var modelData
                    readonly property string text: "cmp-" + modelData.id
                    readonly property var value: compositor.values[modelData.id]
                    function put(value) { compositor.set(modelData.id, value); }
                    width: parent.width
                    sourceComponent: modelData.id === "cursorTheme" ? pointers : modelData.id === "shotPath" ? shots : modelData.id === "layoutMode" ? layouts : line
                    Component { id: pointers; PointerPicker { themes: place.modelData.choices; current: place.value ?? ""; onPicked: value => place.put(value) } }
                    Component { id: shots; ShotFolder { path: place.value ?? "" } }
                    Component { id: layouts; LayoutPicker { choices: place.modelData.choices; current: place.value; onPicked: value => place.put(value) } }
                    Component {
                        id: line
                        Setting {
                            name: Tr.t(place.text)
                            note: Tr.words[place.text + "Text"] ? Tr.t(place.text + "Text") : ""
                            SettingControl { name: parent.parent.name; setting: place.modelData; value: place.value; onPicked: value => place.put(value) }
                        }
                    }
                }
            }
        }
    }
}
