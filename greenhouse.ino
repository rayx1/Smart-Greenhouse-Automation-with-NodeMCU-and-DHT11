/*
  Smart Greenhouse Automation
  Hardware: NodeMCU ESP8266 + DHT11 + 2x Relay
  Controls: Fogger (humidity) + Ventilator (temperature)
  Features: WiFi web app, auto thresholds, manual override

  Wiring:
    DHT11 DATA  → D4 (GPIO2)
    Fogger relay → D5 (GPIO14)  [active HIGH]
    Vent relay   → D6 (GPIO12)  [active HIGH]
*/

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DHT.h>
#include <ArduinoJson.h>

// ─── WiFi ────────────────────────────────────────────────────────────────────
const char* WIFI_SSID = "WIFI";
const char* WIFI_PASS = "12345678";

// ─── Pins ─────────────────────────────────────────────────────────────────────
#define DHT_PIN    D4
#define DHT_TYPE   DHT11
#define FOGGER_PIN D5
#define VENT_PIN   D6

// ─── Objects ──────────────────────────────────────────────────────────────────
DHT dht(DHT_PIN, DHT_TYPE);
ESP8266WebServer server(80);

// ─── Automation config (user-configurable via web) ────────────────────────────
float humThreshold  = 60.0;   // fogger ON when humidity < this (%)
float tempThreshold = 30.0;   // vent   ON when temp    > this (°C)

// ─── Device state ─────────────────────────────────────────────────────────────
struct Device {
  bool state;        // current output state
  bool override;     // true = manual mode
  bool manualState;  // desired state when in manual mode
};
Device fogger = {false, false, false};
Device vent   = {false, false, false};

// ─── Sensor data ──────────────────────────────────────────────────────────────
float temperature = 0.0;
float humidity    = 0.0;
unsigned long lastRead = 0;
const unsigned long READ_INTERVAL = 2000;

// ─── Forward declarations ─────────────────────────────────────────────────────
void readSensor();
void applyAutomation();
void setDevice(Device& dev, bool state);
void handleRoot();
void handleStatus();
void handleConfig();
void handleControl();
String buildHTML();

// ─── Setup ────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  pinMode(FOGGER_PIN, OUTPUT);
  pinMode(VENT_PIN,   OUTPUT);
  digitalWrite(FOGGER_PIN, LOW);
  digitalWrite(VENT_PIN,   LOW);

  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("\nConnecting");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.print("\nReady at http://");
  Serial.println(WiFi.localIP());

  server.on("/",        HTTP_GET,  handleRoot);
  server.on("/status",  HTTP_GET,  handleStatus);
  server.on("/config",  HTTP_POST, handleConfig);
  server.on("/control", HTTP_POST, handleControl);
  server.begin();
}

// ─── Loop ─────────────────────────────────────────────────────────────────────
void loop() {
  server.handleClient();

  if (millis() - lastRead >= READ_INTERVAL) {
    lastRead = millis();
    readSensor();
    applyAutomation();
  }
}

// ─── Sensor ───────────────────────────────────────────────────────────────────
void readSensor() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (!isnan(h) && !isnan(t)) {
    humidity    = h;
    temperature = t;
  }
}

// ─── Automation ───────────────────────────────────────────────────────────────
void applyAutomation() {
  if (!fogger.override)
    setDevice(fogger, humidity < humThreshold);
  else
    setDevice(fogger, fogger.manualState);

  if (!vent.override)
    setDevice(vent, temperature > tempThreshold);
  else
    setDevice(vent, vent.manualState);
}

void setDevice(Device& dev, bool state) {
  dev.state = state;
  if (&dev == &fogger) digitalWrite(FOGGER_PIN, state ? HIGH : LOW);
  else                 digitalWrite(VENT_PIN,   state ? HIGH : LOW);
}

// ─── HTTP handlers ────────────────────────────────────────────────────────────
void handleRoot() {
  server.send(200, "text/html", buildHTML());
}

void handleStatus() {
  StaticJsonDocument<256> doc;
  doc["temperature"]   = round(temperature * 10) / 10.0;
  doc["humidity"]      = round(humidity * 10) / 10.0;
  doc["foggerState"]   = fogger.state;
  doc["foggerManual"]  = fogger.override;
  doc["ventState"]     = vent.state;
  doc["ventManual"]    = vent.override;
  doc["humThreshold"]  = humThreshold;
  doc["tempThreshold"] = tempThreshold;
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void handleConfig() {
  if (server.hasArg("humThreshold"))  humThreshold  = server.arg("humThreshold").toFloat();
  if (server.hasArg("tempThreshold")) tempThreshold = server.arg("tempThreshold").toFloat();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleControl() {
  // POST body: device=fogger|vent & mode=auto|manual & state=on|off
  String device = server.arg("device");
  String mode   = server.arg("mode");
  String state  = server.arg("state");

  Device* dev = nullptr;
  if      (device == "fogger") dev = &fogger;
  else if (device == "vent")   dev = &vent;

  if (dev) {
    dev->override    = (mode == "manual");
    dev->manualState = (state == "on");
    applyAutomation();
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

// ─── Embedded Web App (HTML + CSS + JS) ───────────────────────────────────────
String buildHTML() {
  String html = F(R"rawhtml(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Greenhouse Control</title>
<style>
  *{box-sizing:border-box;margin:0;padding:0}
  body{font-family:'Segoe UI',sans-serif;background:#0d1f13;color:#e8f5e9;min-height:100vh}
  header{background:#1b5e20;padding:16px 24px;display:flex;align-items:center;gap:12px;box-shadow:0 2px 8px #0006}
  header svg{width:32px;height:32px}
  header h1{font-size:1.3rem;font-weight:600}
  header span{margin-left:auto;font-size:.8rem;color:#a5d6a7;font-family:monospace}
  main{max-width:760px;margin:24px auto;padding:0 16px;display:grid;gap:16px}

  /* Cards */
  .card{background:#132d1a;border:1px solid #2e5136;border-radius:12px;padding:20px}
  .card h2{font-size:.75rem;text-transform:uppercase;letter-spacing:.08em;color:#81c784;margin-bottom:16px}

  /* Sensor row */
  .sensors{display:grid;grid-template-columns:1fr 1fr;gap:12px}
  .sensor{background:#0d1f13;border:1px solid #2e5136;border-radius:10px;padding:16px;text-align:center}
  .sensor .val{font-size:2.4rem;font-weight:700;line-height:1}
  .sensor .lbl{font-size:.75rem;color:#81c784;margin-top:4px}
  .sensor.warn .val{color:#ff8a65}
  .sensor.ok   .val{color:#69f0ae}

  /* Device rows */
  .device{display:flex;align-items:center;gap:12px;padding:12px 0;border-bottom:1px solid #1e3a25}
  .device:last-child{border-bottom:none}
  .device-icon{width:40px;height:40px;background:#1b3a22;border-radius:50%;display:flex;align-items:center;justify-content:center;font-size:1.3rem;flex-shrink:0}
  .device-info{flex:1}
  .device-info .name{font-weight:600;font-size:.95rem}
  .device-info .sub{font-size:.75rem;color:#81c784;margin-top:2px}
  .badge{font-size:.7rem;padding:2px 8px;border-radius:999px;font-weight:600}
  .badge.on{background:#1b5e20;color:#69f0ae}
  .badge.off{background:#1a1a2e;color:#555}

  /* Toggle switch */
  .toggle-wrap{display:flex;flex-direction:column;align-items:flex-end;gap:6px}
  .mode-btn{font-size:.7rem;padding:3px 10px;border-radius:6px;border:none;cursor:pointer;font-weight:600;transition:.2s}
  .mode-btn.auto{background:#2e5136;color:#a5d6a7}
  .mode-btn.manual{background:#4a148c;color:#e1bee7}
  .switch{position:relative;width:48px;height:26px}
  .switch input{opacity:0;width:0;height:0}
  .slider{position:absolute;inset:0;background:#1e3a25;border-radius:13px;cursor:pointer;transition:.25s}
  .slider:before{content:'';position:absolute;width:20px;height:20px;left:3px;bottom:3px;background:#555;border-radius:50%;transition:.25s}
  input:checked+.slider{background:#2e7d32}
  input:checked+.slider:before{transform:translateX(22px);background:#69f0ae}
  input:disabled+.slider{opacity:.4;cursor:not-allowed}

  /* Config */
  .config-grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
  .field{display:flex;flex-direction:column;gap:6px}
  .field label{font-size:.75rem;color:#81c784}
  .field input{background:#0d1f13;border:1px solid #2e5136;color:#e8f5e9;border-radius:8px;padding:8px 12px;font-size:1rem;outline:none}
  .field input:focus{border-color:#69f0ae}
  .btn-save{margin-top:12px;background:#2e7d32;color:#fff;border:none;border-radius:8px;padding:10px 24px;font-size:.9rem;font-weight:600;cursor:pointer;transition:.2s}
  .btn-save:hover{background:#388e3c}
  .saved{color:#69f0ae;font-size:.8rem;margin-left:10px;opacity:0;transition:.3s}

  /* Status bar */
  #status-bar{font-size:.72rem;color:#555;text-align:right;padding-bottom:8px}
</style>
</head>
<body>
<header>
  <svg viewBox="0 0 24 24" fill="none" stroke="#69f0ae" stroke-width="1.8">
    <path d="M12 2C6.5 2 3 6 3 10c0 5.25 9 12 9 12s9-6.75 9-12c0-4-3.5-8-9-8z"/>
    <path d="M12 10v6M9 13l3-3 3 3"/>
  </svg>
  <h1>Greenhouse Control</h1>
  <span id="ip-addr"></span>
</header>

<main>
  <!-- Sensor readings -->
  <div class="card">
    <h2>Live Readings</h2>
    <div class="sensors">
      <div class="sensor" id="temp-card">
        <div class="val" id="temp-val">--</div>
        <div class="lbl">Temperature &nbsp;°C</div>
      </div>
      <div class="sensor" id="hum-card">
        <div class="val" id="hum-val">--</div>
        <div class="lbl">Humidity &nbsp;%</div>
      </div>
    </div>
  </div>

  <!-- Device control -->
  <div class="card">
    <h2>Devices</h2>

    <!-- Fogger -->
    <div class="device">
      <div class="device-icon">💧</div>
      <div class="device-info">
        <div class="name">Fogger &nbsp;<span class="badge off" id="fogger-badge">OFF</span></div>
        <div class="sub" id="fogger-sub">Auto — waiting for data</div>
      </div>
      <div class="toggle-wrap">
        <button class="mode-btn auto" id="fogger-mode-btn" onclick="toggleMode('fogger')">AUTO</button>
        <label class="switch">
          <input type="checkbox" id="fogger-sw" disabled onchange="sendControl('fogger',this.checked)">
          <span class="slider"></span>
        </label>
      </div>
    </div>

    <!-- Ventilator -->
    <div class="device">
      <div class="device-icon">🌀</div>
      <div class="device-info">
        <div class="name">Ventilator &nbsp;<span class="badge off" id="vent-badge">OFF</span></div>
        <div class="sub" id="vent-sub">Auto — waiting for data</div>
      </div>
      <div class="toggle-wrap">
        <button class="mode-btn auto" id="vent-mode-btn" onclick="toggleMode('vent')">AUTO</button>
        <label class="switch">
          <input type="checkbox" id="vent-sw" disabled onchange="sendControl('vent',this.checked)">
          <span class="slider"></span>
        </label>
      </div>
    </div>
  </div>

  <!-- Automation config -->
  <div class="card">
    <h2>Automation Thresholds</h2>
    <div class="config-grid">
      <div class="field">
        <label>Fogger ON when humidity &lt;</label>
        <input type="number" id="hum-thresh" min="0" max="100" step="1">
      </div>
      <div class="field">
        <label>Ventilator ON when temp &gt;</label>
        <input type="number" id="temp-thresh" min="0" max="60" step="0.5">
      </div>
    </div>
    <button class="btn-save" onclick="saveConfig()">Save</button>
    <span class="saved" id="saved-msg">Saved!</span>
  </div>

  <div id="status-bar">Connecting...</div>
</main>

<script>
const $ = id => document.getElementById(id);

// Track local manual-mode state (mirrors server state)
const mode = { fogger: 'auto', vent: 'auto' };

async function poll() {
  try {
    const r = await fetch('/status');
    if (!r.ok) throw new Error('no response');
    const d = await r.json();
    update(d);
    $('status-bar').textContent = 'Updated ' + new Date().toLocaleTimeString();
  } catch {
    $('status-bar').textContent = 'Connection error — retrying...';
  }
}

function update(d) {
  // Sensor cards
  const tCard = $('temp-card');
  $('temp-val').textContent = d.temperature.toFixed(1);
  tCard.className = 'sensor ' + (d.temperature > d.tempThreshold ? 'warn' : 'ok');

  const hCard = $('hum-card');
  $('hum-val').textContent = d.humidity.toFixed(1);
  hCard.className = 'sensor ' + (d.humidity < d.humThreshold ? 'warn' : 'ok');

  // Fogger
  applyDeviceUI('fogger', d.foggerState, d.foggerManual,
    `Auto: ON when humidity < ${d.humThreshold}%`);

  // Vent
  applyDeviceUI('vent', d.ventState, d.ventManual,
    `Auto: ON when temp > ${d.tempThreshold}°C`);

  // Thresholds (only if user isn't editing)
  if (document.activeElement !== $('hum-thresh'))  $('hum-thresh').value  = d.humThreshold;
  if (document.activeElement !== $('temp-thresh')) $('temp-thresh').value = d.tempThreshold;
}

function applyDeviceUI(dev, state, isManual, autoLabel) {
  const badge   = $(`${dev}-badge`);
  const sub     = $(`${dev}-sub`);
  const btn     = $(`${dev}-mode-btn`);
  const sw      = $(`${dev}-sw`);

  badge.textContent = state ? 'ON' : 'OFF';
  badge.className   = 'badge ' + (state ? 'on' : 'off');

  if (isManual) {
    mode[dev]        = 'manual';
    btn.textContent  = 'MANUAL';
    btn.className    = 'mode-btn manual';
    sw.disabled      = false;
    sw.checked       = state;
    sub.textContent  = 'Manual override active';
  } else {
    mode[dev]        = 'auto';
    btn.textContent  = 'AUTO';
    btn.className    = 'mode-btn auto';
    sw.disabled      = true;
    sw.checked       = state;
    sub.textContent  = autoLabel;
  }
}

function toggleMode(dev) {
  const next = mode[dev] === 'auto' ? 'manual' : 'auto';
  const sw   = $(`${dev}-sw`);
  fetch('/control', {
    method: 'POST',
    headers: {'Content-Type':'application/x-www-form-urlencoded'},
    body: `device=${dev}&mode=${next}&state=${sw.checked ? 'on' : 'off'}`
  }).then(poll);
}

function sendControl(dev, checked) {
  fetch('/control', {
    method: 'POST',
    headers: {'Content-Type':'application/x-www-form-urlencoded'},
    body: `device=${dev}&mode=manual&state=${checked ? 'on' : 'off'}`
  }).then(poll);
}

async function saveConfig() {
  const hum  = $('hum-thresh').value;
  const temp = $('temp-thresh').value;
  await fetch('/config', {
    method: 'POST',
    headers: {'Content-Type':'application/x-www-form-urlencoded'},
    body: `humThreshold=${hum}&tempThreshold=${temp}`
  });
  const msg = $('saved-msg');
  msg.style.opacity = '1';
  setTimeout(() => msg.style.opacity = '0', 2000);
  poll();
}

poll();
setInterval(poll, 3000);
</script>
</body>
</html>
)rawhtml");
  return html;
}
