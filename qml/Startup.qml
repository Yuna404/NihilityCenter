import QtQuick
import QtQuick.Controls.Basic

// The applications that open with the session, and the environment variables.
TunePage {
    id: root
    title: Tr.t("startup")
    text: Tr.t("startupText").arg(compositor.name)

    // An application by its command, when the menu knows it.
    function known(command) { return compositor.apps.find(app => app.command === command)?.name ?? ""; }

    component Line: Item {
        id: line
        property string name
        property string detail
        signal removed()
        width: parent.width
        height: 52
        Column {
            anchors { left: parent.left; right: out.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 3
            Text { width: parent.width; text: line.name; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
            Text { visible: text !== ""; width: parent.width; text: line.detail; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
        }
        PushButton { id: out; anchors { right: parent.right; verticalCenter: parent.verticalCenter } kind: "danger"; text: Tr.t("remove"); Accessible.name: Tr.t("remove") + " " + line.name; onClicked: line.removed() }
    }
    component Card: Rectangle {
        default property alias content: inside.data
        width: parent.width
        height: inside.implicitHeight + 32
        radius: 16
        color: theme.colors.surface
        border.width: 1
        border.color: theme.colors.border
        Column { id: inside; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16; leftMargin: 20; rightMargin: 20 } spacing: 6 }
    }

    Card {
        Text { text: Tr.t("startApps"); color: theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold }
        Text { visible: compositor.startup.length === 0; topPadding: 6; text: Tr.t("startNone"); color: theme.quiet; font.pixelSize: 13 }
        Repeater {
            model: compositor.startup
            Line { required property string modelData; required property int index; name: root.known(modelData) || modelData; detail: root.known(modelData) ? modelData : ""; onRemoved: compositor.removeStartup(index) }
        }
        Setting {
            name: Tr.t("startAdd")
            Choice {
                width: 280
                Accessible.name: Tr.t("startAdd")
                values: compositor.apps.filter(app => !compositor.startup.includes(app.command))
                current: undefined
                label: app => app ? app.name : Tr.t("ruleChoose")
                onPicked: app => compositor.addStartup(app.command)
            }
        }
        Setting {
            name: Tr.t("startCommand")
            Row {
                spacing: 10
                Field { id: command; width: 280; placeholderText: Tr.t("cmpExample").arg("steam -silent"); Accessible.name: Tr.t("startCommand"); onAccepted: add.clicked() }
                PushButton { id: add; enabled: command.text.trim() !== ""; text: Tr.t("cmpAdd"); onClicked: { compositor.addStartup(command.text); command.clear(); } }
            }
        }
    }

    Card {
        Text { text: Tr.t("envTitle"); color: theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold }
        Text { width: parent.width; bottomPadding: 6; text: Tr.t("envText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
        Repeater {
            model: compositor.environment
            Line { required property var modelData; name: modelData.name; detail: modelData.value; onRemoved: compositor.removeEnvironment(modelData.name) }
        }
        Setting {
            name: Tr.t("envAdd")
            Row {
                spacing: 10
                Field { id: variable; width: 190; placeholderText: Tr.t("cmpExample").arg("MANGOHUD"); Accessible.name: Tr.t("envName"); validator: RegularExpressionValidator { regularExpression: /[A-Za-z_][A-Za-z0-9_]*/ } }
                Field { id: content; width: 150; placeholderText: Tr.t("cmpExample").arg("1"); Accessible.name: Tr.t("envValue"); onAccepted: keep.clicked() }
                PushButton { id: keep; enabled: variable.acceptableInput; text: Tr.t("cmpAdd"); onClicked: { compositor.setEnvironment(variable.text, content.text); variable.clear(); content.clear(); } }
            }
        }
    }
}
