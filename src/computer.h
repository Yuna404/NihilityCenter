#pragma once

#include <QObject>
#include <QVariantMap>

// What the system page shows. Everything is read again when the page opens.
class Computer : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap read() const;
};
