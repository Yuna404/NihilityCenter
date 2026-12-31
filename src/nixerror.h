#pragma once

#include <QString>
#include <QStringList>

#include <functional>

// Understands why Nix or NixOS stopped, from what they wrote. The words for the person are in qml/Tr.qml: "er-" and "erText-".
namespace NixError {

struct Cause {
    QString key; // "space", "network", "syntax"... Empty when it is not known.
    QString subject; // the package, the option or the file it is about
    QString place; // "modules/apps.nix:12", when the mistake is in a file of the configuration
};

// Says if a file of the Nix store is this file of the configuration of the person, and not one of somebody else.
using Mine = std::function<bool(const QString &stored, const QString &name)>;

// A change can build several times: the last try that says something. With activation, only what came after the build.
QString lastTry(const QString &log, bool activation);
Cause find(const QString &log, const Mine &mine = {});
// The part of the log that helps, without the thousands of lines around it.
QString excerpt(const QString &log);
// Without the names of the person and of the computer, the home folder, the addresses and the secrets.
QString clean(const QString &text, const QStringList &names);

} // namespace NixError
