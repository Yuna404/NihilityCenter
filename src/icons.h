#pragma once

#include <QQuickImageProvider>
#include <QStringList>

// The pictures of the applications, from the icon theme of the session: image://app/<name or file>
class AppIcons : public QQuickImageProvider {
public:
    AppIcons();
    // The name that the icon theme uses for an application, or nothing.
    static QString known(const QString &name);
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &wanted) override;
};

// The mouse pointers, drawn from their own files: image://pointer/<theme>/<shape>
class PointerImages : public QQuickImageProvider {
public:
    PointerImages()
        : QQuickImageProvider(Image)
    {
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override;

    static QStringList themes(); // the ones that are installed
    // The first picture of an Xcursor file, in the size that is the nearest, or a null one.
    static QImage read(const QByteArray &data, int wanted);
};
