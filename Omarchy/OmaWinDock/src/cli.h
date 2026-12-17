#pragma once

#include <QStringList>

// The command line, for agents and scripts: everything the window does,
// with no display needed. Returns the exit code, or -1 when the arguments
// ask for the window.
namespace Cli {
bool wantsWindow(const QStringList &args);
int run(const QStringList &args);
}
