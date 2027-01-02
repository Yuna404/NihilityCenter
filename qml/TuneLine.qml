import QtQuick

// One setting of the compositor: its name, what it does, and its control.
Loader {
    id: place
    required property var modelData
    readonly property string text: "cmp-" + modelData.id
    readonly property var value: compositor.values[modelData.id]
    function put(value) { compositor.set(modelData.id, value); }
    width: parent.width
    sourceComponent: modelData.id === "cursorTheme" ? pointers : modelData.id === "shotPath" ? shots : modelData.id === "layoutMode" ? layouts : modelData.id === "gameScreen" ? monitors : line
    Component { id: pointers; PointerPicker { themes: place.modelData.choices; current: place.value ?? ""; onPicked: value => place.put(value) } }
    Component { id: shots; ShotFolder { path: place.value ?? "" } }
    Component { id: layouts; LayoutPicker { choices: place.modelData.choices; current: place.value; onPicked: value => place.put(value) } }
    Component { id: monitors; Setting { name: Tr.t(place.text); note: Tr.t(place.text + "Text"); ScreenChoice { value: place.value ?? ""; name: parent.parent.name; onPicked: value => place.put(value) } } }
    Component {
        id: line
        Setting {
            name: Tr.t(place.text)
            note: Tr.words[place.text + "Text"] ? Tr.t(place.text + "Text") : ""
            SettingControl { name: parent.parent.name; setting: place.modelData; value: place.value; onPicked: value => place.put(value) }
        }
    }
}
