#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>

// Reads the files of Niri (KDL) and Umbriel (TOML) with the place of each piece in the text, so an edit only touches that piece.
namespace ConfigText {

QString readText(const QString &path);
// Through the links, so the dotfiles stay where they are.
bool writeText(const QString &path, const QString &text);
// False for the files of the Nix store, and the ones of somebody else.
bool writable(const QString &path);

// The path of an included file: from the folder of the file that asks for it.
QString included(const QString &path, const QString &from);
QString number(double value);
QString quoted(const QString &text);
// The name of a setting of Umbriel, with quotes when it needs them.
QString umbrielKey(const QString &name);

// The main file of the person.
QString root(bool niri);
// What a new main file must contain to keep the settings of the system. Null when there are none.
QString seed(bool niri);

// Braces inside braces without an end, in a damaged file, would fill the memory of the thread.
struct Depth {
    Depth(int *at, bool *failed) : m_at(at) { *failed |= ++*at > 100; }
    ~Depth() { --*m_at; }
    Q_DISABLE_COPY_MOVE(Depth)

private:
    int *m_at;
};

// ---- KDL ---- //

struct Node {
    QString name;
    QStringList arguments;
    QList<QPair<qsizetype, qsizetype>> places; // of the arguments
    QMap<QString, QString> properties;
    qsizetype start = 0;
    qsizetype end = 0;
    qsizetype open = -1; // the braces of its children
    qsizetype close = -1;
    bool ignored = false; // behind a /-
};

class Kdl {
public:
    explicit Kdl(const QString &text) : m_text(text) { }
    bool failed = false;

    // The nodes up to the end of the text, or to the brace that closes them.
    QList<Node> nodes(qsizetype from, qsizetype *stop = nullptr);
    QList<Node> children(const Node &node) { return node.open < 0 ? QList<Node>() : nodes(node.open + 1); }

private:
    bool starts(const char *word) const { return QStringView(m_text).mid(m_at).startsWith(QLatin1StringView(word)); }
    void blank(bool lines);
    QString value();
    void read(Node *node);

    const QString m_text;
    qsizetype m_at = 0;
    int m_depth = 0;
};

// ---- TOML ---- //

struct Line {
    QStringList path; // with the names of the section. "[]" comes first in a list of sections
    int index = -1; // which one of the list of sections
    qsizetype header = 0; // how many names of the path come from the section
    bool section = false;
    bool inside = false; // between the braces of the value of another line
    qsizetype start = 0;
    qsizetype value = 0;
    qsizetype end = 0; // of the value, or of the brackets of the section
};

class Toml {
public:
    explicit Toml(const QString &text) : m_text(text) { }
    bool failed = false;

    QList<Line> lines();
    // Texts, numbers, booleans, lists and tables.
    static QVariant read(const QString &value);
    // The places of the values of a list that starts here.
    static QList<QPair<qsizetype, qsizetype>> items(const QString &text, qsizetype from);

private:
    void comment();
    void spaces();
    void blank();
    QString string();
    QStringList key();
    void value(QList<Line> *inside = nullptr, const Line &parent = {});
    QVariant content();

    const QString m_text;
    qsizetype m_at = 0;
    int m_depth = 0;
};

// The files, in the order Umbriel puts them together: the last one wins.
QStringList umbrielFiles(const QString &root);

}
