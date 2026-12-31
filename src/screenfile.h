#pragma once

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>

// The screens in the files of Niri (KDL) and Umbriel (TOML). Only the asked values change: comments, order and all the rest stay.
// Values: enabled (bool), mode ("2560x1440@59.951"), scale (double), transform ("90"), position (QPoint),
// vrr (Niri: off, on, demand. Umbriel: its own words), hdr (Umbriel).
namespace ScreenFile {

struct Place {
    QString file; // where the settings of this screen are, or where they will go
    QString section; // the name used there, empty when the screen has no section yet
};

// The names of a screen: its port first, then its make, model and serial.
Place findNiri(const QString &root, const QStringList &names);
Place findUmbriel(const QString &root, const QStringList &names);

// The new text, or a null one when it cannot be read.
QString editNiri(const QString &text, const QString &section, const QString &name, const QVariantMap &values);
QString editUmbriel(const QString &text, const QString &section, const QString &name, const QVariantMap &values);

// "off", "on" or "demand". Niri only tells if it runs now.
QString niriVrr(const QString &text, const QString &section);

// The same values, in the words of Umbriel.
QMap<QString, QString> umbrielWords(const QVariantMap &values);
QString umbrielKey(const QString &name);

}
