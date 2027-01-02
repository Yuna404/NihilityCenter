import QtQuick
import QtQuick.Controls.Basic

// Follows a rebuild, from the first download to the new system.
Rectangle {
    id: root

    readonly property bool stoppable: step === "building" || (step === "activating" && store.asking)
    readonly property bool working: ["building", "activating", "cancelling"].includes(step)
    readonly property bool asking: step === "password"
    property bool showLog: false

    // The last step stays readable while the dialog disappears.
    // The page of the updates shows its own progress: only the password is asked here.
    readonly property bool open: store.state !== "idle" && (!updates.available || !["update", "goback"].includes(store.task) || store.state === "password")
    property string step: ""
    property string problem: ""
    property bool settingUp: false
    property bool restoring: false
    property string task: ""
    property var cause: ({}) // why it failed, see report.cause()
    // The only application that was added: it can be opened at once.
    property var added: ({})
    property bool leaving: false // applications only leave
    property bool desktops: false // a desktop or a login screen: only seen at the next start
    readonly property bool openable: { store.revision; return step === "done" && !!added.key && store.canOpen(added.key, added.packageName ?? ""); }
    // The applications can be tried again at once, when the next try can go better.
    readonly property bool again: step === "failed" && !kind && ["build", "download", "password"].includes(problem) && store.pendingCount > 0
    property string units: "" // the services that did not start: the new system is there all the same
    // There is nothing to look into when the password was not given.
    readonly property bool reported: step === "failed" ? !["password", "not-admin", "elsewhere"].includes(problem) : ["done", "reboot"].includes(step) && (store.skipped.length > 0 || units !== "")
    readonly property string kind: settingUp ? "setup-" : restoring ? "restore-" : task ? task + "-" : ""
    function follow() {
        if (open) {
            step = store.state;
            problem = store.problem;
            settingUp = store.settingUp;
            restoring = store.restoring;
            task = store.task;
            cause = report.cause();
            units = ["done", "reboot"].includes(step) ? Tr.unitsIn(store.log) : "";
            if (step === "building") {
                leaving = !kind && store.pending.length > 0 && store.pending.every(change => !change.adding && !change.changed);
                desktops = !kind && store.pending.some(change => services.items.some(item => item.key === change.key && (item.sessions || item.group === "login")));
                const coming = store.pending.filter(change => change.adding);
                added = coming.length === 1 && !kind && /^(nix|flathub|flake):/.test(coming[0].key) ? { key: coming[0].key, packageName: catalog.app(coming[0].key).packageName } : {};
            }
        }
    }
    Component.onCompleted: follow()
    function send() {
        store.submitPassword(password.text);
        password.clear();
    }
    Connections { target: store; function onStateChanged() { root.follow(); } }

    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Motion.normal; easing.type: Easing.InOutQuad } }
    color: theme.colors.scrim
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel => wheel.accepted = true }

    Rectangle {
        id: card

        // The password makes the card grow downwards: the top stays where it was.
        readonly property real fullHeight: box.implicitHeight + 56
        property real restHeight: fullHeight
        Binding { target: card; property: "restHeight"; value: card.fullHeight; when: !root.asking; restoreMode: Binding.RestoreNone }

        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(20, Math.min((root.height - restHeight) / 2, root.height - fullHeight - 20))
        Behavior on y { enabled: root.visible; NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
        width: Math.min(620, root.width - 60)
        height: fullHeight
        clip: true
        scale: root.open ? 1 : 0.97
        Behavior on scale { ScaleAnimator { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } }
        Behavior on height { enabled: root.visible; NumberAnimation { duration: root.asking ? Motion.slow : Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.standard } } }
        radius: 20
        color: "transparent"
        Glass { anchors.fill: parent }

        Column {
            id: box
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 28 }
            spacing: 14

            Text {
                id: headline
                width: parent.width
                text: root.problem === "elsewhere" ? Tr.t("elsewhere") : root.problem === "half" ? Tr.t(root.kind + "half") : root.task ? Tr.pick(root.kind, root.step) : Tr.t(root.step)
                color: root.step === "failed" ? theme.colors.danger : theme.colors.text
                font.pixelSize: 21
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
            }
            Text {
                id: reason
                width: parent.width
                visible: text !== ""
                text: !root.step ? "" : root.step === "done" && root.desktops ? Tr.t("doneDesktop") : root.step === "done" && root.leaving ? Tr.t("doneRemoved") : root.step === "failed" ? Tr.pick(root.kind, "problem-" + root.problem) : root.step === "cancelling" ? "" : Tr.pick(root.kind, root.step + (store.freed ? "Freed" : "Text")).arg(Tr.french ? store.freed.replace("iB", "io").replace(".", ",") : store.freed)
                color: theme.colors.textMuted
                font.pixelSize: 14
                wrapMode: Text.WordWrap
            }
            Rectangle {
                visible: root.step === "failed" && !!root.cause.key
                width: parent.width
                height: why.implicitHeight + 28
                radius: 12
                color: theme.colors.surfaceAlt
                Column {
                    id: why
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
                    spacing: 5
                    Text { width: parent.width; text: Tr.trouble(root.cause, root.restoring).title; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                    Text { width: parent.width; text: Tr.trouble(root.cause, root.restoring).text; color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                }
            }
            Text {
                width: parent.width
                visible: (root.step === "done" || root.step === "reboot") && store.skipped.length > 0
                text: Tr.t("updatesSkipped").arg(store.skipped.join(", "))
                color: theme.colors.warning
                font.pixelSize: 14
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                visible: root.units !== ""
                text: Tr.t("unitsFailed").arg(root.units)
                color: theme.colors.warning
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            DataReport { width: parent.width; visible: text !== "" && (root.step === "done" || root.step === "reboot") }
            Rectangle {
                id: track
                visible: root.working || root.asking
                width: parent.width
                height: 6
                radius: 3
                clip: true
                color: theme.colors.surfaceAlt
                // Full while the password is asked: the long part is over.
                Rectangle { width: root.asking ? parent.width : 0; height: parent.height; radius: 3; color: theme.colors.accent; Behavior on width { NumberAnimation { duration: Motion.slow; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } } }
                Rectangle {
                    id: runner
                    visible: root.working
                    width: parent.width * 0.3
                    height: parent.height
                    radius: 3
                    color: theme.colors.accent
                    XAnimator on x { running: root.visible && root.working; loops: Animation.Infinite; from: -runner.width; to: track.width; duration: 2200; easing.type: Easing.InOutSine }
                }
            }
            Text { width: parent.width; visible: root.working && !root.showLog; text: store.lastLine; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideMiddle; textFormat: Text.PlainText }

            // ---- Password ---- //
            Column {
                visible: root.asking
                width: parent.width
                topPadding: 4
                spacing: 10
                opacity: root.asking ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Motion.slow } }
                TextField {
                    id: password
                    ContextMenu.menu: null
                    ContextMenu.onRequested: place => EditMenu.show(password, place)
                    width: parent.width
                    height: 44
                    leftPadding: 18
                    rightPadding: 18
                    enabled: root.asking && !store.checking
                    echoMode: TextInput.Password
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    placeholderText: Tr.t("passwordField")
                    Accessible.name: placeholderText
                    placeholderTextColor: theme.colors.textMuted
                    color: theme.colors.text
                    selectionColor: theme.colors.accent
                    selectedTextColor: theme.colors.onAccent
                    font.pixelSize: 14
                    onEnabledChanged: if (enabled) forceActiveFocus()
                    onAccepted: root.send()
                    background: Rectangle {
                        radius: height / 2
                        color: theme.card
                        border.width: 1
                        border.color: store.wrongPassword ? theme.colors.danger : password.activeFocus ? theme.colors.accent : theme.colors.border
                        Behavior on border.color { ColorAnimation { duration: Motion.quick } }
                    }
                }
                Text {
                    width: parent.width
                    text: Tr.t(store.checking ? "passwordChecking" : store.wrongPassword ? "passwordWrong" : "passwordSafety")
                    color: store.wrongPassword ? theme.colors.danger : theme.colors.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
            }
            Text { width: parent.width; visible: copier.visible; text: Tr.t("reportSafe"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
            Rectangle {
                visible: root.showLog
                width: parent.width
                height: 240
                radius: 10
                color: theme.colors.sidebar
                Flickable {
                    id: logView
                    anchors { fill: parent; margins: 12 }
                    clip: true
                    contentHeight: logText.implicitHeight
                    onContentHeightChanged: contentY = Math.max(0, contentHeight - height)
                    ScrollBar.vertical: ScrollBar { }
                    TextEdit { id: logText; ContextMenu.onRequested: place => EditMenu.show(logText, place); width: logView.width; text: root.showLog ? store.log : ""; readOnly: true; selectByMouse: true; color: theme.colors.textMuted; font.family: "monospace"; font.pixelSize: 11; wrapMode: Text.WrapAnywhere; textFormat: TextEdit.PlainText }
                }
            }
            Item {
                width: parent.width
                height: 40
                Row {
                    spacing: 10
                    PushButton { kind: "soft"; text: Tr.t("details"); visible: store.log !== ""; onClicked: root.showLog = !root.showLog }
                    CopyReport { id: copier; tip: false; visible: root.reported; shown: [headline.text, reason.text, root.cause.key ? Tr.trouble(root.cause, root.restoring).title : ""].filter(part => part).join("\n") }
                }
                Row {
                    anchors.right: parent.right
                    visible: root.asking
                    spacing: 10
                    PushButton { kind: "soft"; text: Tr.t("cancel"); enabled: !store.checking; onClicked: { password.clear(); store.cancel(); } }
                    PushButton { text: Tr.pick(root.kind, "continue"); enabled: password.text !== "" && !store.checking; onClicked: root.send() }
                }
                PushButton {
                    anchors { right: end.left; rightMargin: 10 }
                    visible: root.again
                    text: Tr.t("tplAgain")
                    onClicked: { root.showLog = false; store.acknowledge(); store.apply(); }
                }
                PushButton {
                    anchors { right: end.left; rightMargin: 10 }
                    visible: root.openable
                    text: Tr.t("openApp")
                    onClicked: { store.open(root.added.key, root.added.packageName ?? ""); end.clicked(); }
                }
                PushButton {
                    id: end
                    anchors.right: parent.right
                    visible: !root.asking && (root.stoppable || !root.working)
                    kind: root.stoppable || root.openable || root.again ? "soft" : "primary"
                    enabled: root.stoppable || !leftovers.erasing
                    text: Tr.t(root.stoppable ? "cancel" : root.settingUp && root.step === "done" ? "openStore" : "close")
                    onClicked: {
                        if (root.stoppable) {
                            store.cancel();
                        } else if (root.settingUp && root.step === "done") {
                            app.finishSetup();
                        } else if (root.settingUp && root.step === "reboot") {
                            app.closeWindow();
                        } else {
                            root.showLog = false;
                            const flatpak = store.status("service:flatpak", "");
                            const changed = root.step === "done" && (flatpak === "installed" ? store.flathubProblem !== "" : flatpak === "" && store.flathubProblem === "");
                            const renewed = root.step === "done" && root.task === "rebuild";
                            store.acknowledge();
                            leftovers.acknowledge();
                            // The configuration was edited by hand: what the window knows of it can be old.
                            if (changed || renewed)
                                app.startAgain();
                        }
                    }
                }
            }
        }
    }
}
