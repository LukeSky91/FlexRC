#pragma once

// USB serial console: commands for humans and JSON lines for the config page.
//   info          -> {"t":"info",...}
//   json          -> one {"t":"st",...} status line
//   stream on|off -> status line every STREAM_PERIOD_MS
//   tel 1|0       -> "#T {...}" line every TELEMETRY_PERIOD_MS (old dashboard format)
// Lines starting with '{' are JSON for the page; everything else is for humans.

void consolePrintHelp();
void consolePrintStat();
void consoleTick(); // reads commands, sends stream/telemetry lines
