#pragma once

#include <QStringList>

// Commands that need no window, for scripts and agents:
//   tweaks list|get|set|reset|bind|gesture|apply|lua|skill install
// Each takes --json where it prints, and exits 0 or 1 with errors on stderr.
namespace Cli {

// True when the arguments name a command rather than the window.
bool handles(const QStringList &args);
int run(const QStringList &args);
QString usage();

} // namespace Cli
