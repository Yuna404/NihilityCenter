#pragma once

#include <QObject>
#include <QVariant>

// The variables that games start with: the list that Nihility Gaming explains, the graphics card they depend on,
// and the ones that Proton Wineland gives to every game, in ~/.config/proton/config.ini.
class Gaming : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList groups READ groups CONSTANT)
    // The preset of the graphics card of this computer, or nothing: see card().
    Q_PROPERTY(QString card READ card CONSTANT)
    // The variables of the [global] part of the file.
    Q_PROPERTY(QVariantMap everywhere READ everywhere NOTIFY changed)
    // The installed games of Steam: id, name, banner (a picture on the disk, or nothing), wineland (it runs with that Proton),
    // and variables, its own part of the file.
    Q_PROPERTY(QVariantList games READ games NOTIFY changed)
    // When the computer uses its full power: "always" or "game", only while a game runs.
    // Nothing when the system does not offer the choice: it is a service of NihilityOS, for computers that are not laptops.
    Q_PROPERTY(QString performance READ performance NOTIFY changed)
    // False when the file belongs to the configuration of NixOS.
    Q_PROPERTY(bool writable READ writable NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    // True once the games were looked for.
    Q_PROPERTY(bool searched READ searched NOTIFY changed)

public:
    explicit Gaming(QObject *parent = nullptr);

    QVariantList groups() const { return m_groups; }
    QString card() const { return m_card; }
    QVariantMap everywhere() const { return m_everywhere; }
    QVariantList games() const;
    QString performance() const;
    bool writable() const { return m_writable; }
    bool failed() const { return m_failed; }
    bool searched() const { return m_searched; }

    // Reads the file again: it can be edited by hand.
    Q_INVOKABLE void refresh();
    // For every game. An empty value takes the variable out.
    Q_INVOKABLE void set(const QVariantMap &variables);
    Q_INVOKABLE void findGames();
    // The same for one game of Steam, by its number. It wins over the ones of every game.
    Q_INVOKABLE void setGame(const QString &id, const QVariantMap &variables);
    // Steam starts it, and opens first when it is closed. False without Steam.
    Q_INVOKABLE bool play(const QString &id) const;
    // The service of NihilityOS sees the change by itself. "always" takes the file away.
    Q_INVOKABLE void setPerformance(const QString &when);
    Q_INVOKABLE void copy(const QString &text);

    static QString file();
    // The wide picture of a game: the one that the person chose in Steam, or the one that Steam keeps, sometimes one folder deeper.
    static QString banner(const QString &steam, const QString &id);
    static QVariantMap read(const QString &text, const QString &wanted = QStringLiteral("global"));
    // Only touches the lines of these variables in [global], or in the part of a game.
    static QString edit(const QString &text, const QVariantMap &variables, const QString &wanted = QStringLiteral("global"));
    // "rx9000", "rx7000", "rx6000", "amd", "rtx", "gtx", "arc" or "intel", from the numbers of a PCI device.
    static QString card(uint vendor, uint device);

signals:
    void changed();

private:
    static QVariantList lookForGames();
    void write(const QString &part, const QVariantMap &variables);
    void reload();

    QString m_text; // of the file
    QVariantList m_games;
    QVariantList m_groups;
    QString m_card;
    QVariantMap m_everywhere;
    bool m_writable = true;
    bool m_failed = false;
    bool m_looking = false;
    bool m_searched = false;
};
