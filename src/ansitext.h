#pragma once

#include <QVariantMap>

// What a program wrote for a terminal, as text with colors for the console of the interface.
namespace AnsiText {

// The palette of a terminal: "background", "foreground" and "palette", its 16 colors.
// The text holds the colors chosen by the program. A line without any gets the one of what it says.
QString html(const QString &text, const QVariantMap &colors);

// The colors in a file of Ghostty or Underterm. Empty when one of them is missing.
QVariantMap palette(const QString &file);

} // namespace AnsiText
