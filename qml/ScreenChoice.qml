import QtQuick

// The screen where games open: the ones of the compositor, or its name to write when the compositor does not tell them.
Loader {
    id: root
    property string value
    property string name
    signal picked(string value)
    readonly property var ports: screens.items.filter(item => item.enabled).map(item => item.name)
    Component.onCompleted: if (screens.available) screens.refresh()
    sourceComponent: ports.length > 0 ? list : field
    Component {
        id: list
        Choice {
            width: 250
            // One that is unplugged stays in the list while it is chosen.
            values: [""].concat(root.ports, root.value === "" || root.ports.includes(root.value) ? [] : [root.value])
            current: root.value
            label: port => { const title = screens.items.find(item => item.name === port)?.title; return port === "" ? Tr.t("gmScreenAuto") : title && title !== port ? port + " · " + title : port; }
            Accessible.name: root.name
            onPicked: port => root.picked(port)
        }
    }
    Component {
        id: field
        Field {
            width: 130
            horizontalAlignment: Text.AlignHCenter
            placeholderText: "DP-1"
            Accessible.name: root.name
            text: root.value
            validator: RegularExpressionValidator { regularExpression: /[A-Za-z0-9-]{0,24}/ }
            onEditingFinished: if (text !== root.value) root.picked(text)
        }
    }
}
