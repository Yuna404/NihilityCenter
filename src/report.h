#pragma once

#include <QObject>
#include <QVariantMap>

class Store;
class Updates;

// Why a change failed, in a form that the window can put in simple words, and a text to send to somebody who can help.
class Report : public QObject {
    Q_OBJECT

public:
    Report(const Store *store, const Updates *updates, QObject *parent = nullptr);
    // key, subject, place: see NixError::Cause. The key is "unknown" when nothing was recognised,
    // and the map is empty when the message of the store already says it all.
    Q_INVOKABLE QVariantMap cause() const;
    // Puts it in the clipboard. shown: what the person reads in the window, nothing for the computer alone.
    Q_INVOKABLE void copy(const QString &shown) const;
    QString text(const QString &shown) const;
    // The processor, the graphics cards and the memory, with the names of the shops.
    Q_INVOKABLE QVariantMap parts() const;

private:
    QString said() const;

    const Store *m_store;
    const Updates *m_updates;
};
