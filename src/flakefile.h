#pragma once

#include <QString>

// What the first start adds to the flake.nix of someone else. Nothing is written here: it only
// returns the new text, or a problem when the file is not understood. A doubt is a problem.
namespace FlakeFile {

struct Request {
    QString host; // name in nixosConfigurations
    bool onlyHost = true; // false when the flake describes several computers
    QString url; // where Nihility Center is downloaded from
    QString nixpkgs; // name of the nixpkgs input, empty when there is none
};

struct Answer {
    QString text;
    QString problem; // "", "syntax", "inputs", "outputs" or "modules"
};

Answer addStore(const QString &text, const Request &request);
bool mentions(const QString &text, const QString &word);

// The same lines, for someone who adds them by hand.
QString inputLines(const Request &request, const QString &indent);

// A text written as a Nix string, with its quotes.
QString quoted(const QString &text);

}
