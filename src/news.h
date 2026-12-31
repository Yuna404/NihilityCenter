#pragma once

#include <QString>

// Says that a new version of NihilityOS is there, once for each one, then quits: "nihility-center --news".
// A timer of the session starts it, so nothing stays in memory between two looks.
namespace News {

int run(int &argc, char **argv);

// The version that the person already knows about. Seen in the window or told by a message, it is not told again.
bool known(const QString &version);
void remember(const QString &version);

} // namespace News
