#pragma once

#include <QStringList>

// The command line: everything the window can do, without a display, so a
// script or an agent (or `ssh laptop omapower …`) can manage a machine.
namespace Cli {

// Whether these arguments are a command rather than a request for the window.
bool isCommand(const QStringList &args);
// Runs it, printing to stdout (errors to stderr). Returns the exit code.
int run(const QStringList &args);  // --restart / --no-restart anywhere apply to the command

QString usage();

}  // namespace Cli
