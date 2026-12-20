// FlexRC config page: Servo rows and servo calibration card.
"use strict";

// Display names with Polish letters (firmware sends ASCII)
const SERVO_PL = { "lotka L": "Lotka L", "lotka P": "Lotka P", "wysokosc": "Wysokość", "kierunek": "Kierunek" };
function servoLabel(n) { return SERVO_PL[n] || n; }

function buildServos() {
  const box = $("servos");
  box.innerHTML = "";
  if (!info) return;
  info.servos.forEach((s, i) => {
    const row = document.createElement("div");
    row.className = "servo";
    row.innerHTML = `
      <div class="name">${servoLabel(s.n)}<span class="pin">GP${s.pin} · s ${i}</span></div>
      <div class="us" id="svus${i}">– µs</div>
      <label class="sw"><input type="checkbox" id="sw${i}"> sweep</label>
      <input type="range" min="${calOf(i).min}" max="${calOf(i).max}" step="5" value="${calOf(i).ctr}" id="sv${i}">`;
    box.appendChild(row);
    $("sv" + i).oninput = (e) => queueServo(i, e.target.value);
    $("sw" + i).onchange = (e) => e.target.checked ? send("sweep " + i) : send(`s ${i} ${$("sv" + i).value}`);
  });
}

// ---------- servo calibration ----------

function calOf(i) { return (cal && cal[i]) || { min: 1000, ctr: 1500, max: 2000, rev: 0 }; }
function calApply(c, saved) { if (Array.isArray(c)) { cal = c; calSaved = saved !== false; } else { cal = null; } }

function updateServoRanges() {
  if (!info) return;
  info.servos.forEach((_, i) => {
    const sl = $("sv" + i); if (!sl) return;
    sl.min = calOf(i).min; sl.max = calOf(i).max;
  });
}

function buildCal() {
  const box = $("calPick");
  box.innerHTML = "";
  if (!info || !cal) return;
  info.servos.forEach((s, i) => {
    const b = document.createElement("button");
    b.textContent = servoLabel(s.n);
    b.title = `serwo ${i}, GP${s.pin}`;
    b.onclick = () => { calSel = i; calLoadRaw(); renderCal(); };
    box.appendChild(b);
  });
  if (info.hardMin) { $("calRaw").min = $("calRawNum").min = info.hardMin; }
  if (info.hardMax) { $("calRaw").max = $("calRawNum").max = info.hardMax; }
  calLoadRaw();
  renderCal();
}

function calLoadRaw() {
  // start the raw slider where the servo is now (or at its centre)
  const us = lastStatus ? lastStatus.servo[calSel] : calOf(calSel).ctr;
  $("calRaw").value = $("calRawNum").value = us;
  $("calLog").value = 0; $("calLogVal").textContent = "0 %";
}

function deg(us) { return "~" + Math.round(us * US_TO_DEG) + "°"; }

function renderCal() {
  if (!cal) return;
  $("calPick").querySelectorAll("button").forEach((b, i) => b.classList.toggle("on", i === calSel));
  const c = calOf(calSel);
  $("cMin").textContent = c.min; $("cCtr").textContent = c.ctr; $("cMax").textContent = c.max;
  $("cMinS").textContent = `µs · ${deg(c.ctr - c.min)} od środka`;
  $("cMaxS").textContent = `µs · ${deg(c.max - c.ctr)} od środka`;
  $("cRange").textContent = (c.max - c.min) + " µs";
  $("cRangeS").textContent = deg(c.max - c.min) + " całość";
  $("calRev").checked = !!c.rev;
  $("calDirty").classList.toggle("hidden", calSaved);
}

function calErr(text) {
  $("calErr").textContent = text || "";
  $("calErr").classList.toggle("hidden", !text);
}

function calSend(c) {
  const hmin = info.hardMin || 500, hmax = info.hardMax || 2500;
  if (!(hmin <= c.min && c.min < c.ctr && c.ctr < c.max && c.max <= hmax)) {
    calErr(`Nieprawidłowo: musi być ${hmin} ≤ MIN (${c.min}) < ŚRODEK (${c.ctr}) < MAX (${c.max}) ≤ ${hmax}. Nic nie wysłano.`);
    return;
  }
  calErr("");
  send(`cal ${calSel} ${c.min} ${c.ctr} ${c.max} ${c.rev ? 1 : 0}`);
}

let rawTimer = null, rawPending = null;
function calRawSet(us) {
  us = Math.max(+$("calRaw").min, Math.min(+$("calRaw").max, Math.round(us / 5) * 5));
  $("calRaw").value = $("calRawNum").value = us;
  rawPending = us;
  if (rawTimer) return;
  rawTimer = setTimeout(() => { rawTimer = null; if (rawPending !== null) { send(`s ${calSel} ${rawPending}`); rawPending = null; } }, 50);
}
$("calRaw").oninput = (e) => calRawSet(+e.target.value);
$("calRawNum").onchange = (e) => calRawSet(+e.target.value);
document.querySelectorAll("#calCard button.sm").forEach((b) => b.onclick = () => calRawSet(+$("calRaw").value + +b.dataset.step));
$("calSetMin").onclick = () => calSend({ ...calOf(calSel), min: +$("calRaw").value });
$("calSetCtr").onclick = () => calSend({ ...calOf(calSel), ctr: +$("calRaw").value });
$("calSetMax").onclick = () => calSend({ ...calOf(calSel), max: +$("calRaw").value });
$("calRev").onchange = (e) => calSend({ ...calOf(calSel), rev: e.target.checked ? 1 : 0 });
$("calSave").onclick = () => send("calsave");
$("calReset").onclick = () => {
  if (confirm("Przywrócić domyślną kalibrację (1000 / 1500 / 2000 µs, bez odwrócenia) dla wszystkich serw? Zmiana trafi do pamięci dopiero po „Zapisz”.")) send("calreset");
};

let logTimer = null, logPending = null;
$("calLog").oninput = (e) => {
  const v = +e.target.value;
  $("calLogVal").textContent = v + " %";
  logPending = v;
  if (logTimer) return;
  logTimer = setTimeout(() => { logTimer = null; if (logPending !== null) { send(`p ${calSel} ${logPending}`); logPending = null; } }, 50);
};
$("calSweep").onclick = () => send("sweep " + calSel);
$("calCenter").onclick = () => { $("calLog").value = 0; $("calLogVal").textContent = "0 %"; send(`p ${calSel} 0`); };

function queueServo(i, us) {
  pendingServo[i] = us;
  $("sw" + i).checked = false;
  if (servoTimer) return;
  servoTimer = setTimeout(async () => {
    servoTimer = null;
    for (const k of Object.keys(pendingServo)) { await send(`s ${k} ${pendingServo[k]}`); delete pendingServo[k]; }
  }, 50);
}
