// FlexRC config page: DC motor driver (HR8833) options in the throttle card.
// Everything here needs "Pozwól na gaz", except "Hamuj" (stopping is always allowed).
"use strict";

function dcControlsEnabled() { return connected && $("thrArm").checked; }

function renderDc(st) {
  const dc = st && st.dc;
  const isDc = st && st.mode === "dc";
  $("dcBox").classList.toggle("hidden", !isDc || !dc); // fw < 0.8 sends no "dc"
  if (!dc || !isDc) return;
  const en = dcControlsEnabled();
  const fq = st.dcFreq;
  $("dcLive").textContent = `wypełnienie ${dc.duty.toFixed(1)} % · ${fq >= 1000 ? (fq / 1000) + " kHz" : fq + " Hz"}` +
    (dc.out !== st.thr ? ` · rampa ${dc.out} → ${st.thr} %` : "") + (dc.brake ? " · HAMOWANIE" : "");
  $("dcFreqPick").querySelectorAll("button").forEach((b) => { b.classList.toggle("on", +b.dataset.f === fq); b.disabled = !en; });
  [["dcFreq", fq], ["dcMin", st.dcMin], ["dcRamp", dc.ramp]].forEach(([id, v]) => {
    if (document.activeElement !== $(id)) $(id).value = v;
    $(id).disabled = !en;
  });
  $("dcLin").classList.toggle("on", dc.curve === "lin"); $("dcExp").classList.toggle("on", dc.curve === "exp");
  $("dcIa2").checked = dc.ia2;
  $("dcIa2").disabled = !en;
  $("dcIa2Box").classList.toggle("hidden", !dc.ia2);
  $("dcFast").classList.toggle("on", dc.decay === "fast"); $("dcSlow").classList.toggle("on", dc.decay === "slow");
  $("dcFwd").classList.toggle("on", dc.dir === "fwd"); $("dcRev").classList.toggle("on", dc.dir === "rev");
  ["dcLin", "dcExp", "dcFast", "dcSlow"].forEach((id) => $(id).disabled = !en);
  const atZero = st.thr === 0 && dc.out === 0;
  ["dcFwd", "dcRev"].forEach((id) => $(id).disabled = !en || !atZero);
  $("dcBrake").disabled = !connected;
}

function dcNum(id, cmd, min, max) {
  $(id).onchange = (e) => {
    const v = Math.max(min, Math.min(max, Math.round(+e.target.value)));
    e.target.value = v;
    send(cmd + " " + v);
  };
}
dcNum("dcMin", "dcmin", 0, 90);
dcNum("dcRamp", "dcramp", 0, 2000);
$("dcFreq").onchange = (e) => {
  const v = Math.max(500, Math.min(20000, Math.round(+e.target.value)));
  e.target.value = v;
  thrStop(); // the receiver zeroes the throttle when the frequency changes
  send("dcfreq " + v);
};
$("dcFreqPick").querySelectorAll("button").forEach((b) => b.onclick = () => { thrStop(); send("dcfreq " + b.dataset.f); });
$("dcLin").onclick = () => send("dccurve lin");
$("dcExp").onclick = () => send("dccurve exp");
$("dcIa2").onchange = (e) => {
  const on = e.target.checked;
  if (on && !confirm("Użyć GP10 jako IA2 sterownika DC? nRF24 przestanie działać (CE na tym pinie), gaz spadnie do 0. Wyłączenie: odznacz i zrestartuj ESP.")) {
    e.target.checked = false; return;
  }
  thrStop();
  send("dcia2 " + (on ? "on" : "off"));
};
$("dcFast").onclick = () => send("dcdecay fast");
$("dcSlow").onclick = () => send("dcdecay slow");
$("dcFwd").onclick = () => send("dcdir fwd");
$("dcRev").onclick = () => send("dcdir rev");
$("dcBrake").onclick = () => { thrTarget = 0; $("thrSlider").value = 0; $("thrVal").textContent = "0 %"; stopThrottleKeepalive(); send("dcbrake"); };
