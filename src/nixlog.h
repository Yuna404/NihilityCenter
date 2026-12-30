#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QVariantMap>

// Reads what Nix says with --log-format internal-json: the text for the console, and how far the work is.
class NixLog {
public:
    void clear() { *this = {}; }
    // The readable part of this output. A line that is cut waits for its end.
    QByteArray read(const QByteArray &data);
    // percent (-1 as long as Nix has not said what there is to do), copied, copies, built, builds, download ("1.2 GiB").
    QVariantMap progress() const;

private:
    QByteArray line(const QByteArray &line);
    void plan(const QString &text);

    QByteArray m_rest;
    QHash<qint64, int> m_kinds;
    QHash<qint64, QString> m_names; // the package that each build is about
    QHash<qint64, double> m_parts; // the downloads that run, from 0 to 1
    bool m_planned = false;
    int m_copies = 0;
    int m_builds = 0;
    int m_copied = 0;
    int m_built = 0;
    int m_percent = 0;
    QString m_download;
};
