// FlexRC config page: Incoming lines: JSON (t=info/st/cal/gcal) and text for the log.
"use strict";

function handleLine(line) {
  if (line.startsWith("{")) {
    let msg;
    try { msg = JSON.parse(line); }
    catch (e) { if ($("showJson").checked) log("! uszkodzona linia JSON: " + line, "bad"); return; }
    lastRxMs = Date.now();
    if ($("showJson").checked) log(line, "js");
    if (msg.t === "info") { info = msg; calApply(msg.cal, msg.saved); buildServos(); buildCal(); setUi(); }
    else if (msg.t === "st") { lastStatus = msg; render(); }
    else if (msg.t === "cal") { calApply(msg.cal, msg.saved); updateServoRanges(); renderCal(); }
    else if (msg.t === "gcal") { gcalResult(msg); }
    return;
  }
  if (line.includes('{"t":"')) { if ($("showJson").checked) log(line, "js"); return; } // JSON glued to text (lost bytes)
  if (line.startsWith("> json") || line.startsWith("> t ") || line.startsWith("> stream") ||
      line.startsWith("> s ") || line.startsWith("> p ") ||
      /^  (gaz \d+ % \(|serwo \d \([^,]*\): (-?\d+ % -> )?\d+ us$)/.test(line)) return; // page traffic, keep the log readable
  log(line);
}
