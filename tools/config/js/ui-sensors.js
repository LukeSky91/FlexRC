// FlexRC config page: Sensors card: IMU, baro, altitude and gyro zeroing.
"use strict";

const SENSOR_TILES = ["tAcc", "tGyr", "tImuT", "tAlt", "tHpa", "tBaroT"];
function fmt3(v, d) { return v.map((x) => x.toFixed(d)).join(" / "); }
function renderSensors(st) {
  const imu = st && st.imu, baro = st && st.baro;
  $("tAcc").textContent = imu ? fmt3([imu.ax, imu.ay, imu.az], 2) : "brak";
  $("tGyr").textContent = imu ? fmt3([imu.gx, imu.gy, imu.gz], 1) : "brak";
  $("tGyrS").textContent = st && st.gyroBias ? "X / Y / Z · bias " + fmt3(st.gyroBias, 2) : "X / Y / Z";
  $("tImuT").textContent = imu ? imu.temp.toFixed(1) + " °C" : "brak";
  if (imu) {
    // tilt from gravity, valid only when the sensor is not accelerating
    const roll = Math.atan2(imu.ay, imu.az) * 180 / Math.PI;
    const pitch = Math.atan2(-imu.ax, Math.hypot(imu.ay, imu.az)) * 180 / Math.PI;
    $("tAccS").textContent = `|a| ${Math.hypot(imu.ax, imu.ay, imu.az).toFixed(2)} g · przechył ${roll.toFixed(0)}° · pochylenie ${pitch.toFixed(0)}°`;
  } else $("tAccS").textContent = "X / Y / Z";
  $("tAlt").textContent = baro ? baro.alt.toFixed(2) + " m" : "brak";
  $("tHpa").textContent = baro ? baro.hpa.toFixed(1) + " hPa" : "brak";
  $("tBaroT").textContent = baro ? baro.temp.toFixed(1) + " °C" : "brak";
  ["tAcc", "tGyr", "tImuT"].forEach((id) => $(id).className = "v" + (imu ? "" : " bad"));
  ["tAlt", "tHpa", "tBaroT"].forEach((id) => $(id).className = "v" + (baro ? "" : " bad"));
  if (st && st.i2c) {
    const mpu = st.i2c.find((d) => /^MPU/.test(d.n));
    $("tImuS").textContent = mpu ? mpu.n : "MPU";
  }
}

$("btnAlt0").onclick = () => send("alt0");
$("btnGcal").onclick = () => { $("gcalMsg").textContent = "Mierzę… nie ruszaj płytki."; $("gcalMsg").className = "note"; send("gcal"); };
function gcalResult(m) {
  $("gcalMsg").textContent = (m.ok ? "✓ " : "✗ ") + m.msg + (m.ok ? ` · bias ${fmt3(m.bias, 2)} °/s` : "");
  $("gcalMsg").className = m.ok ? "ok" : "bad";
}
