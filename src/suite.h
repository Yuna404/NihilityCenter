#pragma once

#include <QList>
#include <QString>

// The applications of the family. They are one program that is started under several names:
// the code, the settings, the colors and the list of applications are shared.
// To add one: a line here, its pages in qml/Main.qml, its .desktop file and its icon in data/.
struct Member {
    QString id; // the command, the .desktop file, the icon and the name of the window for the compositor
    QString name;
};

namespace Suite {

// The one that stays in the tray, and that does the first start.
inline const QString center = QStringLiteral("nihility-center");
inline const QString store = QStringLiteral("nihility-store");
inline const QString customisation = QStringLiteral("nihility-customisation");
inline const QString gaming = QStringLiteral("nihility-gaming");
inline const QString hello = QStringLiteral("nihility-hello"); // has its own window, qml/Hello.qml

inline const QList<Member> members {
    { store, QStringLiteral("Nihility Store") },
    { center, QStringLiteral("Nihility Center") },
    { customisation, QStringLiteral("Nihility Customisation") },
    { gaming, QStringLiteral("Nihility Gaming") },
    { hello, QStringLiteral("Nihility Hello") },
};

// The one with this name. Any other name is Nihility Center.
inline Member find(const QString &id)
{
    for (const Member &member : members)
        if (member.id == id)
            return member;
    return find(center);
}

} // namespace Suite
