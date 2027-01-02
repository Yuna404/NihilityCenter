#pragma once

#include <QObject>
#include <QString>

// One message on the desktop, with its own icon and a button that turns this kind of message off.
// The one of Qt (QSystemTrayIcon) has neither.
class Message : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    // False when no desktop shows messages.
    bool show(const QString &app, const QString &icon, const QString &title, const QString &text, const QString &see, const QString &mute);

signals:
    void clicked(const QString &token); // the right to come in front, when the desktop gives one
    void muted();
    void closed();

private slots:
    void allow(uint message, const QString &token);
    void press(uint message, const QString &action);
    void end(uint message, uint reason);

private:
    uint m_id = 0;
    bool m_listens = false;
    QString m_token;
};

// Says that a new version of NihilityOS is there, once for each one, then quits: "nihility-center --news".
// A timer of the session starts it, so nothing stays in memory between two looks.
namespace News {

int run(int &argc, char **argv);

// The version that the person already knows about. Seen in the window or told by a message, it is not told again.
bool known(const QString &version);
void remember(const QString &version);

} // namespace News
