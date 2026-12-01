// Mellow: HomeKit RGB strip on a esp32 S2 Mini.
// setup page with pairing QR code: http://mellow.local/
// also: GET /led/R/G/B and GET /rainbow to match the weird old arduino api

#include <HomeSpan.h>
#include <WebServer.h>
#include <uri/UriBraces.h>
#include <QRCodeGenerator.h>
#include "MellowCore.h"
#include "secrets.h"

#define LED_PIN 16
#define LED_COUNT 178
#define STATUS_LED_PIN 15
#define BUTTON_PIN 0
#define HAP_PORT 1201
#define QR_ID "MLLW"
#define FRAME_MS 20
#define STRIP_MAX_MILLIAMPS 9000  // 90% of the 5V 10A supply

Pixel strip(LED_PIN, "GRB");
Pixel::Color colors[LED_COUNT];
mellow::Rgb frame[LED_COUNT];
mellow::Rgb fadeFrom[LED_COUNT];
mellow::Renderer renderer(frame, fadeFrom, LED_COUNT);
mellow::State st;

WebServer web(80);

struct RainbowSwitch;
struct MellowLight;
MellowLight *light;
RainbowSwitch *rainbowSwitch;

void applyState() {
  renderer.set(st, millis());
}

struct MellowLight : Service::LightBulb {
  SpanCharacteristic *on = new Characteristic::On(false);
  SpanCharacteristic *brightness = new Characteristic::Brightness(100);
  SpanCharacteristic *hue = new Characteristic::Hue(0);
  SpanCharacteristic *sat = new Characteristic::Saturation(0);

  MellowLight() {
    new Characteristic::ConfiguredName("Mellow");
    brightness->setRange(1, 100, 1);
  }

  boolean update() override;
};

struct RainbowSwitch : Service::Switch {
  SpanCharacteristic *on = new Characteristic::On(false);

  RainbowSwitch() {
    new Characteristic::ConfiguredName("Rainbow");
  }

  boolean update() override;
};

boolean MellowLight::update() {
  st.power = on->getNewVal();
  st.brightness = brightness->getNewVal();
  st.hue = hue->getNewVal<float>();
  st.sat = sat->getNewVal<float>();

  // choosing a colour or switching off leaves rainbow mode
  bool wasRainbow = st.rainbow;
  if (hue->updated() || sat->updated() || !st.power) mellow::takeLightControl(st);
  else if (on->updated()) st.poweredByRainbow = false;
  if (wasRainbow && !st.rainbow && !rainbowSwitch->on->updated()) rainbowSwitch->on->setVal(false);
  applyState();
  return true;
}

boolean RainbowSwitch::update() {
  mellow::setRainbow(st, on->getNewVal());
  if (!light->on->updated() && light->on->getVal() != st.power) light->on->setVal(st.power);
  applyState();
  return true;
}

// Push st to homekit after a change made over HTTP
void publishState() {
  if (light->on->getVal() != st.power) light->on->setVal(st.power);
  if (light->brightness->getVal() != st.brightness) light->brightness->setVal(st.brightness);
  if (light->hue->getVal<float>() != st.hue) light->hue->setVal(st.hue);
  if (light->sat->getVal<float>() != st.sat) light->sat->setVal(st.sat);
  if (rainbowSwitch->on->getVal() != st.rainbow) rainbowSwitch->on->setVal(st.rainbow);
  applyState();
}

String stateText() {
  if (!st.power) return "off";
  if (st.rainbow) return "rainbow, brightness " + String(st.brightness);
  mellow::Rgb c = mellow::hsvToRgb(st.hue, st.sat, st.brightness);
  return "red: " + String(c.r) + " green: " + String(c.g) + " blue: " + String(c.b);
}

void handleLed() {
  int r = constrain(web.pathArg(0).toInt(), 0, 255);
  int g = constrain(web.pathArg(1).toInt(), 0, 255);
  int b = constrain(web.pathArg(2).toInt(), 0, 255);

  mellow::takeLightControl(st);
  if (r == 0 && g == 0 && b == 0) {
    st.power = false;
  } else {
    float h, s, v;
    mellow::rgbToHsv({(uint8_t)r, (uint8_t)g, (uint8_t)b}, h, s, v);
    st.power = true;
    st.hue = roundf(h);
    st.sat = roundf(s);
    st.brightness = max(1, (int)lroundf(v));
  }
  publishState();
  web.send(200, "text/plain", stateText());
}

void handleRainbow() {
  mellow::setRainbow(st, !st.rainbow);
  publishState();
  web.send(200, "text/plain", "enableRainbowCycle" + String(st.rainbow ? 1 : 0));
}

String qrSvg(const char *text) {
  const uint8_t version = 2;
  const int quiet = 4;
  QRCode qr;
  uint8_t modules[qrcode_getBufferSize(version)];
  qrcode_initText(&qr, modules, version, ECC_MEDIUM, text);

  int size = qr.size + quiet * 2;
  String svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 " + String(size) + " " + String(size) +
               "' shape-rendering='crispEdges'><rect width='100%' height='100%' fill='#fff'/><path fill='#000' d='";
  for (uint8_t y = 0; y < qr.size; y++)
    for (uint8_t x = 0; x < qr.size; x++)
      if (qrcode_getModule(&qr, x, y)) svg += "M" + String(x + quiet) + " " + String(y + quiet) + "h1v1h-1z";
  svg += "'/></svg>";
  return svg;
}

const char PAGE_HEAD[] PROGMEM = R"html(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Mellow</title>
<style>
:root { color-scheme: light dark; --bg: #f5f5f7; --card: #fff; --text: #1d1d1f; --muted: #6e6e73; }
@media (prefers-color-scheme: dark) { :root { --bg: #000; --card: #1c1c1e; --text: #f5f5f7; --muted: #98989d; } }
* { box-sizing: border-box; }
body { margin: 0; padding: 24px 16px; background: var(--bg); color: var(--text);
  font: 17px/1.45 -apple-system, system-ui, sans-serif; }
main { max-width: 380px; margin: 0 auto; }
h1 { font-size: 34px; margin: 0 0 4px; letter-spacing: -0.02em; }
p { margin: 0 0 16px; color: var(--muted); }
.card { background: var(--card); border-radius: 20px; padding: 20px; margin-bottom: 16px; }
.qr { display: block; width: 100%; max-width: 260px; margin: 0 auto 16px; border-radius: 12px; overflow: hidden; }
.code { text-align: center; font: 600 28px/1 ui-monospace, Menlo, monospace; letter-spacing: 0.08em;
  font-variant-numeric: tabular-nums; margin-bottom: 4px; }
.label { text-align: center; font-size: 13px; color: var(--muted); margin: 0; }
ol { margin: 0; padding-left: 22px; }
li { margin-bottom: 6px; }
dl { display: grid; grid-template-columns: auto 1fr; gap: 6px 16px; margin: 0; font-size: 15px; }
dt { color: var(--muted); }
dd { margin: 0; text-align: right; }
button { display: block; width: 100%; margin-top: 16px; padding: 12px; border: 0; border-radius: 12px;
  background: #0a84ff; color: #fff; font: 600 17px/1.2 inherit; cursor: pointer; }
button:active { opacity: 0.7; }
button:disabled { opacity: 0.5; }
button.danger { background: #ff3b30; }
</style>
</head>
<body>
<main>
<h1>Mellow</h1>
)html";

void handleRoot() {
  bool paired = homeSpan.getStatus().first == HS_PAIRED;
  HapQR hapQr;
  String code = PAIRING_CODE;

  String html = FPSTR(PAGE_HEAD);
  if (paired) {
    html += "<p>Paired with Apple Home.</p>";
    html += "<div class='card'><p class='label'>To pair again, remove Mellow from the Home app, then reset pairing here to show the code.</p>"
            "<button class='danger' onclick=\"if(confirm('Reset HomeKit pairing? Mellow will stop working in the Home app until it is added again.')){this.disabled=true;fetch('/unpair',{method:'POST'}).then(()=>location.reload())}\">Reset pairing</button></div>";
  } else {
    html += "<p>Add this light to Apple Home.</p><div class='card'><div class='qr'>";
    html += qrSvg(hapQr.get(code.toInt(), QR_ID, (uint8_t)Category::Lighting));
    html += "</div><div class='code'>" + code.substring(0, 4) + " " + code.substring(4) + "</div>";
    html += "<p class='label'>Setup code</p></div>";
    html += "<div class='card'><ol><li>Open the Home app on your iPhone.</li><li>Tap + then Add Accessory.</li>"
            "<li>Scan the code above, or tap More Options and enter the setup code.</li>"
            "<li>When warned the accessory is uncertified, tap Add Anyway.</li></ol></div>";
  }
  html += "<div class='card'><dl><dt>Light</dt><dd>" + stateText() + "</dd><dt>Address</dt><dd>" +
          WiFi.localIP().toString() + "</dd></dl><button onclick=\"this.disabled=true;fetch('/rainbow').then(()=>location.reload())\">";
  html += st.power && st.rainbow ? "Turn rainbow off" : "Turn rainbow on";
  html += "</button></div></main></body></html>";
  web.send(200, "text/html", html);
}

void handleUnpair() {
  homeSpan.processSerialCommand("U");
  web.send(200, "text/plain", "unpaired");
}

void onConnection(int count) {
  if (count == 1) web.begin();
}

void setup() {
  Serial.begin(115200);

  homeSpan.setStatusPin(STATUS_LED_PIN);
  homeSpan.setControlPin(BUTTON_PIN);
  homeSpan.setPortNum(HAP_PORT);
  homeSpan.setHostNameSuffix("");
  homeSpan.setQRID(QR_ID);
  homeSpan.setWifiCredentials(WIFI_SSID, WIFI_PASSWORD);
  homeSpan.setConnectionCallback(onConnection);
  homeSpan.begin(Category::Lighting, "Mellow", "mellow", "MellowESP");
  homeSpan.setPairingCode(PAIRING_CODE);

  new SpanAccessory();
  new Service::AccessoryInformation();
  new Characteristic::Identify();
  new Characteristic::Name("Mellow");
  new Characteristic::Manufacturer("Mellow");
  new Characteristic::Model("MellowESP");
  light = new MellowLight();
  rainbowSwitch = new RainbowSwitch();

  web.on("/", handleRoot);
  web.on(UriBraces("/led/{}/{}/{}"), handleLed);
  web.on("/rainbow", handleRainbow);
  web.on("/unpair", HTTP_POST, handleUnpair);

  strip.set(Pixel::RGB(0, 0, 0), LED_COUNT);
}

void loop() {
  homeSpan.poll();
  web.handleClient();

  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame < FRAME_MS) return;
  lastFrame = now;

  if (renderer.render(now)) {
    float k = mellow::currentScale(frame, LED_COUNT, STRIP_MAX_MILLIAMPS);
    for (int i = 0; i < LED_COUNT; i++)
      colors[i] = Pixel::RGB(mellow::scaled(frame[i].r, k), mellow::scaled(frame[i].g, k), mellow::scaled(frame[i].b, k));
    strip.set(colors, LED_COUNT);
  }
}
