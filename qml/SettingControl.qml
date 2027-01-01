import QtQuick
import QtQuick.Controls.Basic

// The control that fits a setting: a box, a slider with its number, a list, a color or a text.
Loader {
    id: root

    // "type", and "from", "to", "step", "percent" (0.5 is shown as 50 %), "choices" or "free" (another value can be written)
    property var setting: ({ type: "bool" })
    property var value
    property string name
    // One value, once the choice is made.
    signal picked(var value)

    function label(value) {
        const text = "cmpValue-" + value;
        return value === undefined || value === null || value === "" ? Tr.t("cmpValue-none") : Tr.words[text] ? Tr.t(text) : String(value);
    }
    readonly property int times: setting.percent ? 100 : 1
    function round(value) { return setting.type === "int" ? Math.round(value) : Math.round(value * 1000) / 1000; }

    sourceComponent: setting.type === "bool" ? yes : setting.type === "int" || setting.type === "float" ? number : setting.type === "enum" ? list
                   : setting.type === "color" ? color : setting.type === "size" ? size : text

    Component {
        id: yes
        Check {
            width: 24
            height: 38
            checked: root.value === true
            Accessible.name: root.name
            nextCheckState: () => checkState
            onClicked: root.picked(root.value !== true)
        }
    }
    Component {
        id: number
        Row {
            spacing: 14
            Slider {
                id: slider
                readonly property real real: Number(root.value ?? root.setting.from)
                width: 200
                height: 38
                padding: 0
                from: Math.min(root.setting.from, real)
                to: Math.max(root.setting.to, real)
                stepSize: root.setting.step
                value: real
                Accessible.name: root.name
                // Written once, when it is released.
                onPressedChanged: if (!pressed && root.round(value) !== real) root.picked(root.round(value))
                onMoved: if (!pressed) root.picked(root.round(value))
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
            Field {
                id: exact
                readonly property string shown: String(root.setting.percent ? Math.round(slider.value * 100) : root.round(slider.value)).replace(".", Tr.french ? "," : ".")
                width: 76
                horizontalAlignment: Text.AlignHCenter
                text: shown
                onShownChanged: text = shown
                Accessible.name: root.name
                validator: RegularExpressionValidator { regularExpression: /-?[0-9]*[.,]?[0-9]*/ }
                onEditingFinished: {
                    const value = Number(text.replace(",", ".")) / root.times;
                    if (text !== "" && !isNaN(value) && root.round(value) !== root.round(slider.real))
                        root.picked(root.round(value));
                    else
                        text = shown;
                }
            }
            Text { visible: root.setting.percent === true; anchors.verticalCenter: parent.verticalCenter; text: "%"; color: theme.quiet; font.pixelSize: 14 }
        }
    }
    Component {
        id: list
        Row {
            id: choices
            readonly property var known: root.setting.choices ?? []
            readonly property bool other: root.setting.free === true && root.value !== undefined && root.value !== null && !known.includes(root.value)
            property bool writing: other
            spacing: 10
            Choice {
                Accessible.name: root.name
                values: (choices.known.includes(root.value) || choices.other || !root.value ? choices.known : choices.known.concat([root.value])).concat(root.setting.free ? ["..."] : [])
                current: choices.writing ? "..." : root.value ?? undefined
                label: value => value === "..." ? Tr.t("cmpOther") : root.setting.free && Tr.words["lang-" + value] ? Tr.t("lang-" + value) : root.label(value)
                onPicked: value => { choices.writing = value === "..."; if (value !== "...") root.picked(value); }
            }
            Field { visible: choices.writing; width: 120; text: root.value ?? ""; Accessible.name: root.name; onEditingFinished: if (text !== String(root.value ?? "")) root.picked(text) }
        }
    }
    Component {
        id: color
        Row {
            spacing: 10
            Rectangle { width: 38; height: 38; radius: 12; border.width: 1; border.color: theme.colors.border; color: shade.valid ? shade.qt(shade.text) : "transparent" }
            Field {
                id: shade
                readonly property bool valid: /^#([0-9a-fA-F]{3,4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(text)
                // The transparency comes last there, and first in Qt.
                function qt(text) { return text.length === 9 ? "#" + text.slice(7) + text.slice(1, 7) : text.length === 5 ? "#" + text[4] + text[4] + text[1] + text[1] + text[2] + text[2] + text[3] + text[3] : text; }
                width: 126
                text: root.value ?? ""
                placeholderText: "#ff4769"
                Accessible.name: root.name
                onEditingFinished: if (text !== (root.value ?? "")) { if (valid) root.picked(text); else text = root.value ?? ""; }
            }
        }
    }
    Component {
        id: size
        Row {
            id: sides
            spacing: 10
            function send() {
                if (Number(wide.text) > 0 && Number(tall.text) > 0)
                    root.picked(Number(wide.text) + "x" + Number(tall.text));
            }
            Field { id: wide; width: 80; horizontalAlignment: Text.AlignHCenter; text: String(root.value ?? "").split("x")[0] ?? ""; validator: IntValidator { bottom: 1; top: 20000 } Accessible.name: root.name; onEditingFinished: sides.send() }
            Text { anchors.verticalCenter: parent.verticalCenter; text: "×"; color: theme.quiet; font.pixelSize: 14 }
            Field { id: tall; width: 80; horizontalAlignment: Text.AlignHCenter; text: String(root.value ?? "").split("x")[1] ?? ""; validator: IntValidator { bottom: 1; top: 20000 } Accessible.name: root.name; onEditingFinished: sides.send() }
        }
    }
    Component {
        id: text
        Field {
            text: root.value ?? ""
            placeholderText: Tr.t("cmpValue-none")
            Accessible.name: root.name
            onEditingFinished: if (text !== String(root.value ?? "")) root.picked(text)
        }
    }
}
