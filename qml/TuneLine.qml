import QtQuick

// One setting of the compositor: its name, what it does, and its control.
Loader {
    id: place
    required property var modelData
    readonly property string text: "cmp-" + modelData.id
    readonly property var value: compositor.values[modelData.id]
    function put(value) { compositor.set(modelData.id, value); }
    width: parent.width
    sourceComponent: modelData.id === "cursorTheme" ? pointers : modelData.id === "shotPath" ? shots : modelData.id === "layoutMode" ? layouts : modelData.id === "gameScreen" ? monitors : modelData.id === "steamSize" ? steam : line
    Component { id: pointers; PointerPicker { themes: place.modelData.choices; current: place.value ?? ""; onPicked: value => place.put(value) } }
    Component { id: shots; ShotFolder { path: place.value ?? "" } }
    Component { id: layouts; LayoutPicker { choices: place.modelData.choices; current: place.value; onPicked: value => place.put(value) } }
    Component { id: monitors; Setting { name: Tr.t(place.text); note: Tr.t(place.text + "Text"); ScreenChoice { value: place.value ?? ""; name: parent.parent.name; onPicked: value => place.put(value) } } }
    // In the system, not in the compositor: it asks first, then builds.
    Component {
        id: steam
        Setting {
            name: Tr.t(place.text)
            note: Tr.t(place.text + "Text")
            Choice {
                readonly property list<string> usual: ["auto", "1.25", "1.5", "1.75", "2"]
                enabled: store.state === "idle"
                values: usual.includes(store.steamSize) ? usual : usual.concat(store.steamSize)
                current: store.steamSize
                label: size => size === "auto" ? Tr.t("steamAuto") : Math.round(Number(size) * 100) + " %"
                Accessible.name: parent.parent.name
                onPicked: size => { if (size !== store.steamSize) saveFirst.ask(() => store.changeSteamSize(size), { title: Tr.t("steamSure").arg(label(size)), text: Tr.t("steamSureText") }); }
            }
        }
    }
    Component {
        id: line
        Setting {
            name: Tr.t(place.text)
            note: Tr.words[place.text + "Text"] ? Tr.t(place.text + "Text") : ""
            SettingControl { name: parent.parent.name; setting: place.modelData; value: place.value; onPicked: value => place.put(value) }
        }
    }
}
