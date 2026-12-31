#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

// Folders in the colors of the wallpaper, for the shells that do not paint them (DMS does it by itself).
// The painted folders are a small theme on top of the real one, with a new name for each color: an open application then forgets the old pictures.
// The colors of each pack come from DankMaterialShell (core/internal/iconfolders, MIT License, Copyright 2025 Avenge Media LLC).
namespace FolderPaint {

struct Colors {
    QString front;
    QString back;
    QString glyph; // the drawing on the folder
    bool dark = true;
    bool good() const { return !front.isEmpty() && !glyph.isEmpty(); }
};

// The sections of an index.theme, with their values.
QMap<QString, QMap<QString, QString>> readIndex(const QString &path);

// The theme under the painted one, made here or by DMS.
QString base(const QString &theme);
bool known(const QString &theme);
Colors colors(const QString &front, const QString &glyph, bool dark);
// Nothing when this picture is not a folder with colors.
QString recolor(const QString &theme, const QString &svg, const Colors &colors);
// Makes the painted theme in this folder, and gives its name. The theme itself when it cannot be painted.
QString make(const QStringList &folders, const QString &theme, const Colors &colors, const QString &into);
// Deletes the painted themes, except these ones.
void clean(const QString &folder, const QStringList &keep);

// ---- Noctalia ---- //

// Noctalia writes its colors for us, then calls "nihility-center --paint-folders", each time they change.
bool on();
// Gives the problem: "locked", or "colors" when Noctalia gives none.
QString turn(bool on);
Colors now();

} // namespace FolderPaint
