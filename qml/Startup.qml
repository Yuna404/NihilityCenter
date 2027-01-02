import QtQuick
import QtQuick.Controls.Basic

// The applications that open with the session, and the environment variables.
TunePage {
    id: root
    title: Tr.t("startup")
    text: Tr.t("startupText").arg(compositor.name)

    // An application by its command, or by its program: "steam -silent" is Steam, not one of its games.
    function known(command) {
        const program = text => text.split(" ").find(word => word !== "env" && !word.includes("="))?.split("/").pop();
        return compositor.apps.find(app => app.command === command) ?? compositor.apps.find(app => !/flatpak run|:\/\//.test(app.command) && program(app.command) === program(command));
    }

    component Line: Item {
        id: line
        property string name
        property string detail
        property bool gone: false
        property string icon
        property bool pictured: false
        signal removed()
        width: parent.width
        height: 52
        Rectangle {
            id: picture
            visible: line.pictured
            anchors.verticalCenter: parent.verticalCenter
            width: visible ? 38 : 0
            height: 38
            radius: 11
            color: theme.colors.surfaceAlt
            MenuIcon { visible: line.icon !== ""; anchors.centerIn: parent; width: 28; height: 28; source: line.icon; name: line.name }
            Icon { visible: line.icon === ""; anchors.centerIn: parent; width: 18; height: 18; name: "terminal"; color: theme.quiet }
        }
        Column {
            anchors { left: picture.right; leftMargin: line.pictured ? 14 : 0; right: out.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 3
            Text { width: parent.width; text: line.name; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
            Text { visible: text !== ""; width: parent.width; text: line.detail; color: line.gone ? theme.colors.warning : theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
        }
        PushButton { id: out; anchors { right: parent.right; verticalCenter: parent.verticalCenter } kind: "danger"; text: Tr.t("remove"); Accessible.name: Tr.t("remove") + " " + line.name; onClicked: line.removed() }
    }
    TuneCard {
        title: Tr.t("startApps")
        Text { visible: compositor.startup.length === 0; topPadding: 6; text: Tr.t("startNone"); color: theme.quiet; font.pixelSize: 13 }
        Repeater {
            model: compositor.startup
            Line { required property string modelData; required property int index; readonly property var app: root.known(modelData); pictured: true; icon: app?.icon ?? ""; name: app?.name ?? modelData; gone: !compositor.runnable(modelData); detail: gone ? Tr.t("startGone") : modelData === "nihility-hello --first" ? Tr.t("startHello") : app && app.command !== modelData ? modelData : ""; onRemoved: compositor.removeStartup(index) }
        }
        Setting {
            name: Tr.t("startAdd")
            AppPicker { text: Tr.t("ruleChoose"); without: app => compositor.startup.includes(app.command); onPicked: app => compositor.addStartup(app.command) }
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

    TuneCard {
        title: Tr.t("envTitle")
        Text { width: parent.width; bottomPadding: 6; text: Tr.t("envText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
        Repeater {
            model: compositor.environment
            Line { required property var modelData; name: modelData.name; detail: modelData.value; onRemoved: compositor.removeEnvironment(modelData.name) }
        }
        Setting {
            id: environment
            name: Tr.t("envAdd")
            Row {
                spacing: 10
                Field { id: variable; width: Math.min(190, (environment.width - keep.width - 20) * 0.55); placeholderText: Tr.t("cmpExample").arg("MANGOHUD"); Accessible.name: Tr.t("envName"); validator: RegularExpressionValidator { regularExpression: /[A-Za-z_][A-Za-z0-9_]*/ } }
                Field { id: content; width: Math.min(150, (environment.width - keep.width - 20) * 0.45); placeholderText: Tr.t("cmpExample").arg("1"); Accessible.name: Tr.t("envValue"); onAccepted: keep.clicked() }
                PushButton { id: keep; enabled: variable.acceptableInput; text: Tr.t("cmpAdd"); onClicked: { compositor.setEnvironment(variable.text, content.text); variable.clear(); content.clear(); } }
            }
        }
    }
}
