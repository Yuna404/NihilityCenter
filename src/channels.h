#pragma once

#include "catalog.h"

#include <QObject>
#include <QPointer>
#include <QProcess>

// Where the applications of nixpkgs come from: the stable NixOS of the moment, or unstable. The choice is remembered.
// Three names are used: "stable", "unstable", and "" for the nixpkgs that the configuration already has.
class Channels : public QObject {
    Q_OBJECT
    // The one on screen, "stable" or "unstable". Empty when the configuration has another one and nothing else is known yet.
    Q_PROPERTY(QString active READ active NOTIFY changed)
    Q_PROPERTY(QString source READ source NOTIFY changed)
    // The number of the stable one: 26.11, then 27.05... Empty until it is known.
    Q_PROPERTY(QString number READ number NOTIFY changed)
    Q_PROPERTY(QStringList available READ available NOTIFY changed)

public:
    // One exact version of nixpkgs.
    struct Pin {
        QString name; // nixos-26.11
        QString commit;
        bool valid() const { return !name.isEmpty() && !commit.isEmpty(); }
    };

    explicit Channels(const QString &flake, QObject *parent = nullptr);

    QString active() const;
    // What a new application uses: "" when the configuration has the chosen channel, or when the other one is not known.
    QString source() const;
    QString number() const { return m_stable.name.section(u'-', 1); }
    QStringList available() const;
    Pin pin(const QString &source) const { return source == QLatin1String("stable") ? m_stable : source == QLatin1String("unstable") ? m_unstable : Pin(); }
    // The source that gives this channel, and the channel that a source gives.
    QString from(const QString &channel) const { return channel != own() && pin(channel).valid() ? channel : QString(); }
    Q_INVOKABLE QString shown(const QString &source) const { return source.isEmpty() ? own() : source; }
    // nixos-26.11
    Q_INVOKABLE QString name(const QString &channel) const { return from(channel).isEmpty() ? configuration() : pin(channel).name; }
    // The nixpkgs to show, ready for Nix.
    Channel current() const;
    QString configuration() const { return readChannel(m_flake).name; }
    QString input() const { return readChannel(m_flake).input; }
    // The very first answer is on its way: better wait than show the wrong list.
    bool waiting() const { return m_git && !m_stable.valid(); }

    Q_INVOKABLE void choose(const QString &channel);
    // Asks which NixOS is the stable one and where each channel is, once a week.
    void check();

signals:
    void changed();

private:
    QString own() const;
    void read(const QString &answer);
    void end();

    QString m_flake;
    QString m_settings;
    QString m_state;
    QString m_choice;
    Pin m_stable;
    Pin m_unstable;
    QPointer<QProcess> m_git;
};
