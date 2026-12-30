#pragma once

#include <QString>
#include <QUrl>

// Where a flake lives. A "project" is "owner/project" on GitHub, "gitlab:owner/project" or
// "codeberg:owner/project" elsewhere. A "source" always says its forge: "github:owner/project".
namespace Forge {

using namespace Qt::StringLiterals;

inline QString name(const QString &project) { return project.contains(u':') ? project.section(u':', 0, 0) : u"github"_s; }
inline QString path(const QString &project) { return project.section(u':', -1); }
inline QString source(const QString &project) { return name(project) + u':' + path(project); }
inline QString project(const QString &source) { return source.startsWith("github:"_L1) ? source.mid(7) : source; }

// The address that git understands.
inline QString repository(const QString &project)
{
    const QString forge = name(project);
    return u"https://"_s + (forge == "gitlab"_L1 ? u"gitlab.com/"_s : forge == "codeberg"_L1 ? u"codeberg.org/"_s : u"github.com/"_s) + path(project);
}

// The Nix code that opens "github:owner/project/commit?dir=folder". nix/open.nix does the same.
// "codeberg:" is ours, git opens it. The archives of the others are faster, but they never have the submodules.
inline QString opened(const QString &reference)
{
    const QString whole = reference.section(u'?', 0, 0);
    const QString folder = reference.section(u"?dir="_s, 1);
    const QString git = u"builtins.getFlake \"git+"_s + repository(project(whole.section(u'/', 0, 1))) + u"?rev="_s + whole.section(u'/', 2) + u"&shallow=1&submodules=1"_s
        + (folder.isEmpty() ? QString() : u"&dir="_s + folder) + u'"';
    if (reference.startsWith("codeberg:"_L1))
        return u'(' + git + u')';
    return u"(let archive = builtins.getFlake \""_s + reference + u"\"; in "
        "if (import (archive.outPath + \"/flake.nix\")).inputs.self.submodules or false then "_s + git + u" else archive)"_s;
}

// One file of a project, at a branch, a tag, a commit or "HEAD".
inline QString raw(const QString &project, const QString &version, const QString &file)
{
    const QString forge = name(project);
    if (forge == "gitlab"_L1)
        return u"https://gitlab.com/"_s + path(project) + u"/-/raw/"_s + version + u'/' + file;
    if (forge == "codeberg"_L1)
        return u"https://codeberg.org/api/v1/repos/"_s + path(project) + u"/raw/"_s + file + (version == "HEAD"_L1 ? QString() : u"?ref="_s + version);
    return u"https://raw.githubusercontent.com/"_s + path(project) + u'/' + version + u'/' + file;
}

inline QString gitlabApi(const QString &project)
{
    return u"https://gitlab.com/api/v4/projects/"_s + QString::fromLatin1(QUrl::toPercentEncoding(path(project))) + u"/repository/"_s;
}

// All the files of a project.
inline QUrl tree(const QString &project, const QString &version)
{
    const QString forge = name(project);
    if (forge == "gitlab"_L1)
        return QUrl::fromEncoded((gitlabApi(project) + u"tree?recursive=true&per_page=100&ref="_s + version).toUtf8());
    if (forge == "codeberg"_L1)
        return QUrl(u"https://codeberg.org/api/v1/repos/"_s + path(project) + u"/git/trees/"_s + version + u"?recursive=true"_s);
    return QUrl(u"https://api.github.com/repos/"_s + path(project) + u"/git/trees/"_s + version + u"?recursive=1"_s);
}

// The last changes of a branch, or of the usual one.
inline QUrl commits(const QString &project, const QString &branch)
{
    const QString forge = name(project);
    if (forge == "gitlab"_L1)
        return QUrl::fromEncoded((gitlabApi(project) + u"commits?per_page=100"_s + (branch.isEmpty() ? QString() : u"&ref_name="_s + branch)).toUtf8());
    if (forge == "codeberg"_L1)
        return QUrl(u"https://codeberg.org/api/v1/repos/"_s + path(project) + u"/commits?limit=50"_s + (branch.isEmpty() ? QString() : u"&sha="_s + branch));
    return QUrl(u"https://api.github.com/repos/"_s + path(project) + u"/commits?per_page=100"_s + (branch.isEmpty() ? QString() : u"&sha="_s + branch));
}

} // namespace Forge
