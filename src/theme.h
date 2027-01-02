#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <algorithm>

// The colors of the interface: Acheron dark, Acheron light, or the file written by matugen in
// ~/.config/nihility-center/theme.json. That file is read again when it changes.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    // The colors of the terminal: background, foreground, and palette, its 16 colors.
    Q_PROPERTY(QVariantMap terminal READ terminal NOTIFY changed)
    Q_PROPERTY(QVariantList hero READ hero NOTIFY changed)
    Q_PROPERTY(QString choice READ choice WRITE setChoice NOTIFY changed)
    Q_PROPERTY(QVariantList choices READ choices NOTIFY changed)
    Q_PROPERTY(double transparency READ transparency WRITE setTransparency NOTIFY transparencyChanged)
    Q_PROPERTY(QColor quiet READ quiet NOTIFY quietChanged)
    Q_PROPERTY(QColor card READ card NOTIFY quietChanged)
    Q_PROPERTY(QColor cardHover READ cardHover NOTIFY quietChanged)
    Q_PROPERTY(double glass READ glass NOTIFY quietChanged)
    Q_PROPERTY(double maxTransparency READ maxTransparency CONSTANT)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QStringList folded READ folded NOTIFY foldedChanged)
    Q_PROPERTY(QStringList hidden READ hidden NOTIFY hiddenChanged)
    // A message on the desktop for each update of NihilityOS, see news.cpp.
    Q_PROPERTY(bool announce READ announce WRITE setAnnounce NOTIFY announceChanged)
    // A backup is offered before applications are installed or removed.
    Q_PROPERTY(bool announceFlakes READ announceFlakes WRITE setAnnounceFlakes NOTIFY announceFlakesChanged)
    Q_PROPERTY(bool menuFolded READ menuFolded WRITE setMenuFolded NOTIFY menuFoldedChanged)
    Q_PROPERTY(bool offerSave READ offerSave WRITE setOfferSave NOTIFY offerSaveChanged)
    Q_PROPERTY(bool french READ french NOTIFY languageChanged)

public:
    explicit Theme(QObject *parent = nullptr);
    QVariantMap colors() const { return m_colors; }
    QVariantList hero() const { return m_hero; }
    QVariantMap terminal() const { return m_terminal; }
    // The output of a program, with these colors.
    Q_INVOKABLE QString paint(const QString &output) const;
    QString choice() const;
    void setChoice(const QString &choice);
    QVariantList choices() const;

    // Only the background: the texts, the cards and the pictures stay solid.
    double transparency() const { return m_transparency; }
    double maxTransparency() const { return 0.8; }
    void setTransparency(double value);
    // The muted text written on the background. It gets stronger with the transparency, to stay readable.
    QColor quiet() const;
    // The background of the cards: a little of the blurred wallpaper shows through, when the window is transparent.
    QColor card() const { return seeThrough(QStringLiteral("surface"), 0.45); }
    QColor cardHover() const { return seeThrough(QStringLiteral("surfaceHover"), 0.45); }
    // How opaque the color of the popups is, see Glass.qml.
    double glass() const { return 1 - std::min(0.45, shownAtMost()); }
    Q_INVOKABLE void save() const;

    // "fr", "en", or "" for the language of the system.
    QString language() const { return m_language; }
    void setLanguage(const QString &language);
    bool french() const;

    bool announce() const { return m_announce; }
    bool announceFlakes() const { return m_announceFlakes; }
    bool menuFolded() const { return m_menuFolded; }
    bool offerSave() const { return m_offerSave; }
    void setAnnounce(bool on);
    void setAnnounceFlakes(bool on);
    void setMenuFolded(bool on);
    void setOfferSave(bool on);

    // The categories of the menu that are closed.
    QStringList folded() const { return m_folded; }
    Q_INVOKABLE void fold(const QString &category);

    // The advice that the user does not want to see anymore.
    QStringList hidden() const { return m_hidden; }
    Q_INVOKABLE void hide(const QString &advice);

signals:
    void changed();
    void transparencyChanged();
    void quietChanged();
    void languageChanged();
    void foldedChanged();
    void hiddenChanged();
    void announceChanged();
    void announceFlakesChanged();
    void menuFoldedChanged();
    void offerSaveChanged();

private:
    void readSettings();
    void load();
    void useLanguage() const;
    QVariantMap terminalColors(bool own);
    QString m_folder;
    QString m_choice;
    QString m_language;
    QStringList m_folded;
    QStringList m_hidden;
    bool m_announce = true;
    bool m_announceFlakes = true;
    bool m_menuFolded = false;
    bool m_offerSave = true;
    // What a card or a popup can let through. Never more than 18 % of the wallpaper: a white one keeps the text readable.
    double shownAtMost() const { return 0.18 / std::max(m_transparency, 0.01); }
    QColor seeThrough(const QString &color, double part) const;

    double m_transparency = 0;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QVariantMap m_matugen;
    QVariantMap m_terminal;
    QVariantMap m_colors;
    QVariantList m_hero;
};
