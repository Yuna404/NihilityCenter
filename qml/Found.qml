import QtQuick

// What a search finds in every page of Nihility Customisation. The settings can be changed right there.
TunePage {
    id: root

    required property string wanted
    required property var pages
    signal opened(string page)

    readonly property var near: pages.filter(page => Tr.has([page, page + "Text", "seek-" + page].map(key => Tr.words[key] ? Tr.t(key).replace("%1", compositor.name) : "").join(" "), wanted))
    readonly property var groups: {
        const found = [];
        for (const page of pages)
            for (const item of (compositor.pages[page] ?? []).concat(page === "screens" && store.steamSize ? [{ id: "steamSize", group: "oldApps" }] : [])) {
                const name = "cmp-" + item.id;
                const title = Tr.t("cmpGroup-" + item.group);
                if (!Tr.words[name] || !Tr.has([title, Tr.t(name), Tr.words[name + "Text"] ? Tr.t(name + "Text") : "", Tr.words["seek-" + item.id] ? Tr.t("seek-" + item.id) : ""].join(" "), wanted))
                    continue;
                let group = found.find(one => one.page === page && one.id === item.group);
                if (!group)
                    found.push(group = { page: page, id: item.group, title: Tr.t(page) + "  ·  " + title, items: [] });
                group.items.push(item);
            }
        return found;
    }

    title: Tr.t("seekTitle").arg(wanted)

    Flow {
        visible: root.near.length > 0
        width: parent.width
        spacing: 10
        Repeater { model: root.near; PushButton { required property string modelData; kind: "soft"; text: Tr.t("seekOpen").arg(Tr.t(modelData)); onClicked: root.opened(modelData) } }
    }
    Repeater {
        model: root.groups
        TuneCard {
            id: card
            required property var modelData
            title: modelData.title
            Repeater { model: card.modelData.items; TuneLine { } }
        }
    }
    Text { visible: root.near.length + root.groups.length === 0; width: parent.width; text: Tr.t("seekNothing"); color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }
}
