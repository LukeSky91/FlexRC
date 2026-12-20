// FlexRC config page: Throttle: ESC/DC mode, keepalive, STOP.
"use strict";

// ---------- throttle ----------
function stopThrottleKeepalive() { if (thrKeepalive) { clearInterval(thrKeepalive); thrKeepalive = null; } }
function thrStop() {
  thrTarget = 0; $("thrSlider").value = 0; $("thrVal").textContent = "0 %";
  stopThrottleKeepalive();
  send("t 0");
}
$("thrArm").onchange = () => { if (!$("thrArm").checked) thrStop(); setUi(); if (lastStatus) renderDc(lastStatus); };
$("thrSlider").oninput = (e) => {
  thrTarget = +e.target.value;
  $("thrVal").textContent = thrTarget + " %";
  send("t " + thrTarget);
  stopThrottleKeepalive();
  if (thrTarget > 0) thrKeepalive = setInterval(() => connected && send("t " + thrTarget), 2000);
};
async function setMode(m) {
  if (lastStatus && lastStatus.mode === m) return;
  if (!confirm(`Przełączyć wyjście gazu na ${m.toUpperCase()}? Gaz zostanie wyzerowany.`)) return;
  $("thrArm").checked = false; thrStop(); setUi();
  await send("mode " + m);
}
$("modeEsc").onclick = () => setMode("esc");
$("modeDc").onclick = () => setMode("dc");

$("btnStop").onclick = () => {
  $("thrArm").checked = false; thrStop(); send("c"); setUi();
  if (info) info.servos.forEach((_, i) => { $("sv" + i).value = calOf(i).ctr; $("sw" + i).checked = false; });
};
$("btnCenter").onclick = $("btnStop").onclick;
