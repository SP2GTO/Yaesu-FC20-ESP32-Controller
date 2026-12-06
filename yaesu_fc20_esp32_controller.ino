/*
 * ======================================================================================
 * STEROWNIK TUNERA ANTENOWEGO YAESU FC-20 (ESP32 DEVKIT + ST7789 + CAT SNIFFER + PWA)
 * Autor projektu: SP2GTO | Wersja: v16 (Skaner i konfiguracja Wi-Fi z poziomu enkodera)
 * ======================================================================================
 * OBSŁUGA KONFIGURACJI WI-FI Z EKRANU:
 * - Przytrzymaj przycisk enkodera (SW) przez > 1.5 sekundy, aby wejść w ekran wyboru Wi-Fi.
 * - Obracaj enkoderem, aby wybrać sieć z listy (lub opcję [TRYB AP] / [WYJSCIE]).
 * - Krótko wciśnij enkoder, aby zatwierdzić sieć i przejść do wpisywania hasła.
 * - Przy wpisywaniu hasła: obrót zmienia znak, krótkie kliknięcie zatwierdza znak i przechodzi
 *   dalej, a długie przytrzymanie (> 1.5 s) zapisuje hasło w pamięci Flash i łączy z siecią!
 *   (W trakcie wpisywania dostępne są też znaki specjalne: [OK] zatwierdza, [<-] kasuje).
 * - Przycisk TUNE w dowolnym momencie anuluje konfigurację i wraca do ekranu głównego.
 * ======================================================================================
 * SCHEMAT POŁĄCZEŃ PINÓW (ESP32 DEVKIT 30 / 38 PIN):
 *
 * 1. WYŚWIETLACZ GRAFICZNY TFT 2" 240x320 (STEROWNIK ST7789 - LOGIKA 3.3V):
 *    - VCC  -> 3V3 (ESP32)
 *    - GND  -> GND (ESP32)
 *    - SCL  -> GPIO 18 (Hardware VSPI SCK)
 *    - SDA  -> GPIO 23 (Hardware VSPI MOSI)
 *    - RES  -> GPIO 4  (Reset)
 *    - DC   -> GPIO 2  (Data / Command)
 *    - CS   -> GPIO 5  (Chip Select)
 *    - BLK  -> 3V3     (Podświetlenie ekranu)
 *
 * 2. TUNER ANTENOWY YAESU FC-20 (GNIAZDO MINI-DIN 8-PIN - LOGIKA 5V TTL!):
 *    - DATA OUT (TX tunera, 5V) -> GPIO 25 (RX1) [Dzielnik napięcia 5V->3.3V: 1.8k + 3.3k]
 *    - DATA IN  (RX tunera)     -> GPIO 26 (TX1) [Przez rezystor zabezpieczający 470 Ohm]
 *    - +13.8V DC                -> Zasilacz 13.8V
 *    - GND                      -> Wspólna masa (GND ESP32 + GND zasilacza 13.8V)
 *
 * 3. PASYWNY PODSŁUCH CAT (TRÓJNIK NA KABLU FT-847 <-> PC):
 *    - TX z radia FT-847 (Pin 2 w DB-9) -> Wejście RS232 konwertera MAX3232 (3.3V)
 *    - Wyjście TTL 3.3V z MAX3232       -> GPIO 16 (RX2 w ESP32)
 *
 * 4. ENKODER OBROTOWY Z PRZYCISKIEM:
 *    - CLK (A) -> GPIO 32 | DT (B) -> GPIO 33 | SW -> GPIO 27 | VCC -> 3V3 | GND -> GND
 *
 * 5. PRZYCISKI, PRZEKAŹNIK PTT, DIODY LED I CZUJNIKI:
 *    - Przycisk TUNE -> GPIO 13 (do GND)
 *    - Wyjście PTT   -> GPIO 14
 *    - LED Zielona   -> GPIO 19 (rezystor 220-330 Ohm do GND)
 *    - LED Czerwona  -> GPIO 21 (rezystor 220-330 Ohm do GND)
 *    - Pomiar 13.8V  -> GPIO 34 (Dzielnik: 47kOhm od +13.8V, 10kOhm do GND + 100nF)
 *    - Czujnik DS18B20 -> GPIO 22 (Rezystor podciągający 4.7kOhm między GPIO 22 a 3V3)
 * ======================================================================================
 */

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Preferences.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <esp_wifi.h>

// ================= DOMYŚLNA KONFIGURACJA WI-FI (GDY BRAK ZAPISU W NVS) =================
const char* DEFAULT_WIFI_SSID     = "TWOJA_NAZWA_WIFI_2.4GHz";
const char* DEFAULT_WIFI_PASSWORD = "TWOJE_HASLO_WIFI";

// Tryb awaryjny Access Point (gdy brak domowego routera)
const char* AP_SSID               = "SP2GTO-FC20";
const char* AP_PASSWORD           = "sp2gto123";

// Hasło zabezpieczające przycisk TUNE w aplikacji PWA
const String WEB_TUNE_PIN         = "sp2gto";
// ======================================================================================

// Piny wyświetlacza ST7789 (VSPI)
#define TFT_CS    5
#define TFT_RST   4
#define TFT_DC    2

Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
Preferences preferences;
WebServer server(80);

// Piny komunikacji
#define SNIFF_RADIO_TX_PIN  16
#define TUNER_RX_PIN        25
#define TUNER_TX_PIN        26

// Piny sterujące i sygnalizacyjne
const int TUNE_BTN_PIN  = 13;
const int PTT_RELAY_PIN = 14;
const int LED_GREEN_PIN = 19;
const int LED_RED_PIN   = 21;

// Piny enkodera
const int ENC_CLK_PIN   = 32;
const int ENC_DT_PIN    = 33;
const int ENC_SW_PIN    = 27;

// Piny telemetrii
const int VOLTAGE_ADC_PIN = 34;
const int ONE_WIRE_BUS    = 22;
const float VOLTAGE_DIVIDER_RATIO = 5.70;
const float VOLTAGE_CALIBRATION_FACTOR = 1.00;

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature tempSensors(&oneWire);

// Zmienne systemowe
unsigned long currentFreqKHz = 14200;
unsigned long lastSentFreqKHz = 0;
unsigned long lastCatActivityTime = 0;
const unsigned long CAT_TIMEOUT_MS = 3000;

byte currentModeCode = 0xFF;
bool isCatActive = false;

String savedSsid = "";
String savedPass = "";
bool forceApMode = false;

String webSourceStr = "MANUAL";
String webTunerStatus = "GOTOWY";
bool isPttOn = false;
volatile uint8_t lastWifiReason = 0;

// Bufor sniffera CAT
byte radioBuf[5] = {0};
int radioBufIdx = 0;
unsigned long lastRadioByteTime = 0;

// Zmienne dekodera kwadraturowego enkodera
volatile int8_t encDelta = 0;
volatile uint8_t encOldState = 0;
unsigned long lastEncoderMoveTime = 0;
bool encoderPendingUpdate = false;
bool flashPendingSave = false;

const unsigned long stepSizes[] = {10, 100, 1000};
int stepIndex = 1;

// Zmienne telemetrii
float currentSupplyVoltage = 0.0;
float currentTempC = -127.0;
unsigned long lastTelemetryTime = 0;
bool tempConversionStarted = false;

// Kolory RGB565
#define ST77XX_BLACK    0x0000
#define ST77XX_WHITE    0xFFFF
#define ST77XX_GREEN    0x07E0
#define ST77XX_RED      0xF800
#define ST77XX_YELLOW   0xFFE0
#define ST77XX_BLUE     0x001F
#define ST77XX_CYAN     0x07FF
#define ST77XX_GRAY     0x7BEF
#define ST77XX_DARKBLUE 0x0010

// ================= DEKLARACJE FUNKCJI =================
byte bcdToDec(byte val);
byte decToBcd(byte val);
void setStatusLeds(bool greenState, bool redState);
void IRAM_ATTR readEncoderISR();
void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info);
void showSplashScreen();
void drawInterfaceStatic();
void redrawFullMainScreen();
void updateFrequencyDisplay(unsigned long freqKHz);
void updateSourceDisplay(String source, String details, uint16_t color);
void updateTunerStatus(String status, String ptt, uint16_t statusColor);
void updateTelemetryDisplay(float voltage, float tempC);
void updateNetworkBar(String text, uint16_t color);
void updateTelemetry();
String getModeName(byte modeByte);
void sniffRadioLine();
void parseRadioStatusFrame(byte* buf);
void handleManualEncoder();
void updateManualStatusLine();
void handleTunerResponse(byte response);
void sendTunerCommand(byte command, unsigned long freqKHz);
void startTuningSequence(unsigned long freqKHz);
void connectToConfiguredWiFi();
void runWiFiConfigMenu();
String runPasswordInputScreen(String targetSsid);
void handleRoot();
void handleManifest();
void handleIconSvg();
void handleApiStatus();
void handleApiFreq();
void handleApiTune();

// ================= ZASOBY APLIKACJI PWA =================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<meta name="theme-color" content="#0f172a">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<link rel="manifest" href="/manifest.json">
<link rel="icon" type="image/svg+xml" href="/icon.svg">
<link rel="apple-touch-icon" href="/icon.svg">
<title>SP2GTO FC-20 ATU</title>
<style>
  * { box-sizing: border-box; user-select: none; -webkit-tap-highlight-color: transparent; }
  body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; padding: 14px; display: flex; flex-direction: column; align-items: center; }
  .card { background: #1e293b; border-radius: 16px; padding: 16px; width: 100%; max-width: 420px; box-shadow: 0 10px 25px rgba(0,0,0,0.4); margin-bottom: 12px; border: 1px solid #334155; }
  .header { display: flex; justify-content: space-between; align-items: center; border-bottom: 1px solid #334155; padding-bottom: 10px; margin-bottom: 12px; }
  .callsign { font-size: 1.4em; font-weight: 800; color: #38bdf8; letter-spacing: 1px; }
  .subtitle { font-size: 0.78em; color: #94a3b8; }
  .freq-box { text-align: center; background: #020617; border-radius: 12px; padding: 16px 10px; border: 1px solid #1e293b; margin-bottom: 12px; }
  .freq-val { font-size: 2.7em; font-weight: 800; color: #4ade80; font-family: monospace; letter-spacing: -1px; }
  .freq-unit { font-size: 1.1em; color: #94a3b8; margin-left: 4px; }
  .status-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; margin-bottom: 12px; }
  .stat-item { background: #0f172a; padding: 10px; border-radius: 10px; text-align: center; border: 1px solid #334155; }
  .stat-label { font-size: 0.72em; color: #94a3b8; text-transform: uppercase; margin-bottom: 3px; }
  .stat-val { font-size: 1.0em; font-weight: 700; color: #f8fafc; }
  .tune-btn { width: 100%; padding: 18px; font-size: 1.25em; font-weight: 800; border: none; border-radius: 12px; background: linear-gradient(135deg, #2563eb, #1d4ed8); color: white; cursor: pointer; box-shadow: 0 4px 15px rgba(37,99,235,0.4); transition: transform 0.1s; }
  .tune-btn:active { transform: scale(0.97); }
  .tune-btn.ptt-on { background: linear-gradient(135deg, #dc2626, #991b1b); box-shadow: 0 4px 15px rgba(220,38,38,0.5); }
  .step-row { display: grid; grid-template-columns: repeat(4, 1fr); gap: 6px; margin-bottom: 10px; }
  .band-grid { display: grid; grid-template-columns: repeat(5, 1fr); gap: 6px; }
  .btn-sm { background: #334155; color: #f8fafc; border: none; padding: 11px 4px; border-radius: 8px; font-weight: 700; font-size: 0.85em; cursor: pointer; }
  .btn-sm:active { background: #475569; transform: scale(0.96); }
  .pin-row { display: flex; gap: 8px; align-items: center; margin-top: 10px; }
  .pin-input { flex: 1; background: #0f172a; border: 1px solid #334155; color: #f8fafc; padding: 9px 12px; border-radius: 8px; font-size: 0.95em; }
  .badge { font-size: 0.72em; padding: 3px 8px; border-radius: 99px; background: #064e3b; color: #34d399; font-weight: 700; }
  .badge.offline { background: #7f1d1d; color: #fca5a5; }
</style>
</head>
<body>

<div class="card">
  <div class="header">
    <div>
      <div class="callsign">SP2GTO</div>
      <div class="subtitle">Yaesu FC-20 ATU Controller</div>
    </div>
    <span id="connBadge" class="badge">ONLINE</span>
  </div>

  <div class="freq-box">
    <span id="freqVal" class="freq-val">--.---</span><span class="freq-unit">MHz</span>
  </div>

  <div class="status-grid">
    <div class="stat-item">
      <div class="stat-label">Źródło</div>
      <div id="srcVal" class="stat-val">--</div>
    </div>
    <div class="stat-item">
      <div class="stat-label">Status ATU</div>
      <div id="atuVal" class="stat-val">--</div>
    </div>
    <div class="stat-item">
      <div class="stat-label">Zasilanie</div>
      <div id="voltVal" class="stat-val">--.- V</div>
    </div>
    <div class="stat-item">
      <div class="stat-label">Temperatura</div>
      <div id="tempVal" class="stat-val">--.- °C</div>
    </div>
  </div>

  <button id="tuneBtn" class="tune-btn" onclick="triggerTune()">STROJENIE (TUNE)</button>

  <div class="pin-row">
    <span style="font-size:0.8em; color:#94a3b8;">PIN PTT:</span>
    <input type="password" id="pinInput" class="pin-input" placeholder="Wpisz PIN (np. sp2gto)">
  </div>
</div>

<div class="card" id="manualCard">
  <div style="font-size:0.8em; color:#94a3b8; margin-bottom:8px; font-weight:700;">Przestrajanie ręczne (gdy brak CAT)</div>
  <div class="step-row">
    <button class="btn-sm" onclick="stepFreq(-100)">-100k</button>
    <button class="btn-sm" onclick="stepFreq(-10)">-10k</button>
    <button class="btn-sm" onclick="stepFreq(10)">+10k</button>
    <button class="btn-sm" onclick="stepFreq(100)">+100k</button>
  </div>
  <div style="font-size:0.8em; color:#94a3b8; margin-bottom:8px; font-weight:700;">Szybki wybór pasma</div>
  <div class="band-grid">
    <button class="btn-sm" onclick="setFreq(1850)">160m</button>
    <button class="btn-sm" onclick="setFreq(3700)">80m</button>
    <button class="btn-sm" onclick="setFreq(7150)">40m</button>
    <button class="btn-sm" onclick="setFreq(10120)">30m</button>
    <button class="btn-sm" onclick="setFreq(14200)">20m</button>
    <button class="btn-sm" onclick="setFreq(18130)">17m</button>
    <button class="btn-sm" onclick="setFreq(21250)">15m</button>
    <button class="btn-sm" onclick="setFreq(24940)">12m</button>
    <button class="btn-sm" onclick="setFreq(28500)">10m</button>
    <button class="btn-sm" onclick="setFreq(50150)">6m</button>
  </div>
</div>

<script>
  let currentFreq = 14200;
  let catActive = false;

  if (localStorage.getItem('fc20_pin')) {
    document.getElementById('pinInput').value = localStorage.getItem('fc20_pin');
  }
  document.getElementById('pinInput').addEventListener('change', (e) => {
    localStorage.setItem('fc20_pin', e.target.value);
  });

  function vib() { if (navigator.vibrate) navigator.vibrate(35); }

  async function fetchStatus() {
    try {
      const res = await fetch('/api/status');
      const d = await res.json();
      currentFreq = d.freq;
      catActive = d.cat;

      document.getElementById('freqVal').innerText = (d.freq / 1000).toFixed(3);
      document.getElementById('srcVal').innerText = d.source;
      document.getElementById('atuVal').innerText = d.status;
      document.getElementById('voltVal').innerText = d.volt.toFixed(1) + ' V';
      document.getElementById('tempVal').innerText = (d.temp > -50) ? d.temp.toFixed(1) + ' °C' : 'BRAK';

      const badge = document.getElementById('connBadge');
      badge.innerText = 'ONLINE';
      badge.className = 'badge';

      const tuneBtn = document.getElementById('tuneBtn');
      if (d.ptt) {
        tuneBtn.innerText = 'NADAWANIE (PTT ON)...';
        tuneBtn.className = 'tune-btn ptt-on';
      } else {
        tuneBtn.innerText = 'STROJENIE (TUNE)';
        tuneBtn.className = 'tune-btn';
      }

      document.getElementById('manualCard').style.opacity = d.cat ? '0.45' : '1.0';
    } catch (e) {
      const badge = document.getElementById('connBadge');
      badge.innerText = 'OFFLINE';
      badge.className = 'badge offline';
    }
  }

  async function setFreq(khz) {
    if (catActive) return;
    vib();
    await fetch('/api/freq?val=' + khz);
    fetchStatus();
  }

  function stepFreq(delta) {
    if (catActive) return;
    let next = currentFreq + delta;
    if (next < 1800) next = 1800;
    if (next > 54000) next = 54000;
    setFreq(next);
  }

  async function triggerTune() {
    vib();
    const pin = document.getElementById('pinInput').value;
    const res = await fetch('/api/tune?pin=' + encodeURIComponent(pin));
    if (res.status === 403) {
      alert('Błędny kod PIN PTT!');
    }
    fetchStatus();
  }

  setInterval(fetchStatus, 1000);
  fetchStatus();
</script>
</body>
</html>
)rawliteral";

const char MANIFEST_JSON[] PROGMEM = R"rawliteral({
  "name": "SP2GTO FC-20 ATU Controller",
  "short_name": "FC-20 ATU",
  "start_url": "/",
  "display": "standalone",
  "background_color": "#0f172a",
  "theme_color": "#0f172a",
  "icons": [
    {
      "src": "/icon.svg",
      "sizes": "any",
      "type": "image/svg+xml"
    }
  ]
})rawliteral";

const char ICON_SVG[] PROGMEM = R"rawliteral(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512">
  <rect width="512" height="512" rx="110" fill="#0f172a"/>
  <rect x="24" y="24" width="464" height="464" rx="90" fill="none" stroke="#38bdf8" stroke-width="18"/>
  <text x="256" y="220" font-family="sans-serif" font-weight="900" font-size="96" fill="#38bdf8" text-anchor="middle">SP2GTO</text>
  <text x="256" y="330" font-family="monospace" font-weight="700" font-size="72" fill="#4ade80" text-anchor="middle">FC-20</text>
</svg>)rawliteral";

// ================= IMPLEMENTACJA FUNKCJI =================

byte bcdToDec(byte val) { return ((val / 16 * 10) + (val % 16)); }
byte decToBcd(byte val) { return ((val / 10 * 16) + (val % 10)); }

void setStatusLeds(bool greenState, bool redState) {
  digitalWrite(LED_GREEN_PIN, greenState ? HIGH : LOW);
  digitalWrite(LED_RED_PIN, redState ? HIGH : LOW);
}

void IRAM_ATTR readEncoderISR() {
  static const int8_t encStates[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  encOldState <<= 2;
  uint8_t cur = (digitalRead(ENC_CLK_PIN) << 1) | digitalRead(ENC_DT_PIN);
  encOldState |= (cur & 0x03);
  encDelta += encStates[(encOldState & 0x0F)];
}

void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    lastWifiReason = info.wifi_sta_disconnected.reason;
  }
}

void showSplashScreen() {
  tft.fillScreen(ST77XX_BLACK);
  tft.drawRect(8, 8, 224, 304, ST77XX_BLUE);
  tft.drawRect(12, 12, 216, 296, ST77XX_CYAN);

  tft.setCursor(48, 55);
  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(4);
  tft.print("SP2GTO");

  tft.drawFastHLine(30, 105, 180, ST77XX_GRAY);

  tft.setCursor(36, 125);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);
  tft.print("PROJEKT WLASNY");

  tft.setCursor(24, 155);
  tft.setTextColor(ST77XX_YELLOW);
  tft.setTextSize(2);
  tft.print("STEROWNIK TUNERA");

  tft.setCursor(54, 185);
  tft.setTextColor(ST77XX_GREEN);
  tft.setTextSize(2);
  tft.print("YAESU FC-20");

  tft.drawRect(30, 240, 180, 16, ST77XX_WHITE);
  setStatusLeds(true, true);

  for (int i = 0; i <= 174; i += 6) {
    tft.fillRect(33, 243, i, 10, ST77XX_GREEN);
    delay(45);
  }
  setStatusLeds(false, false);
  delay(200);
}

void drawInterfaceStatic() {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 240, 48, ST77XX_DARKBLUE);
  tft.drawRect(0, 0, 240, 48, ST77XX_CYAN);

  tft.setCursor(84, 6);
  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(2);
  tft.print("SP2GTO");

  tft.setCursor(18, 28);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(1);
  tft.print("PROJEKT: STEROWNIK FC-20 BY SP2GTO");

  tft.drawFastHLine(0, 114, 240, ST77XX_GRAY);
  tft.drawFastHLine(0, 184, 240, ST77XX_GRAY);
  tft.drawFastHLine(0, 258, 240, ST77XX_GRAY);
  tft.drawFastHLine(0, 300, 240, ST77XX_DARKBLUE);
}

void redrawFullMainScreen() {
  drawInterfaceStatic();
  updateFrequencyDisplay(currentFreqKHz);
  if (isCatActive && currentModeCode != 0xFF) {
    updateSourceDisplay("CAT SNIFF (PC)", "MODE: " + getModeName(currentModeCode), ST77XX_GREEN);
  } else {
    updateManualStatusLine();
  }
  updateTunerStatus(webTunerStatus, isPttOn ? "PTT: ON" : "PTT: OFF", ST77XX_GREEN);
  updateTelemetryDisplay(currentSupplyVoltage, currentTempC);
}

void updateFrequencyDisplay(unsigned long freqKHz) {
  unsigned long mhz = freqKHz / 1000;
  unsigned long khz = freqKHz % 1000;
  char buf[16];
  snprintf(buf, sizeof(buf), "%2lu.%03lu", mhz, khz);

  tft.fillRect(10, 62, 160, 32, ST77XX_BLACK);
  tft.setCursor(10, 62);
  tft.setTextColor(ST77XX_GREEN);
  tft.setTextSize(4);
  tft.print(buf);

  tft.setCursor(175, 74);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);
  tft.print("MHz");
}

void updateSourceDisplay(String source, String details, uint16_t color) {
  tft.fillRect(8, 124, 224, 50, ST77XX_BLACK);
  tft.setTextWrap(false);
  tft.setCursor(8, 124);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);
  tft.print("SRC: " + source);
  
  tft.setCursor(8, 150);
  tft.setTextColor(color);
  tft.setTextSize(2);
  tft.print(details);
}

void updateTunerStatus(String status, String ptt, uint16_t statusColor) {
  webTunerStatus = status;
  isPttOn = ptt.startsWith("PTT: ON");

  tft.fillRect(8, 194, 224, 56, ST77XX_BLACK);
  tft.setTextWrap(false);
  tft.setCursor(8, 194);
  tft.setTextColor(statusColor);
  tft.setTextSize(2);
  tft.print("ATU: " + status);
  
  tft.setCursor(8, 222);
  tft.setTextColor(isPttOn ? ST77XX_RED : ST77XX_GRAY);
  tft.setTextSize(2);
  tft.print(ptt);
}

void updateTelemetryDisplay(float voltage, float tempC) {
  tft.fillRect(6, 268, 228, 26, ST77XX_BLACK);
  tft.setTextWrap(false);

  uint16_t voltColor = ST77XX_CYAN;
  if (voltage < 11.5 || voltage > 15.0) voltColor = ST77XX_RED;
  else if (voltage < 12.2) voltColor = ST77XX_YELLOW;

  char vBuf[16];
  snprintf(vBuf, sizeof(vBuf), "U:%4.1fV", voltage);
  tft.setCursor(8, 271);
  tft.setTextColor(voltColor);
  tft.setTextSize(2);
  tft.print(vBuf);

  tft.setCursor(124, 271);
  if (tempC < -50.0 || tempC > 125.0) {
    tft.setTextColor(ST77XX_GRAY);
    tft.setTextSize(2);
    tft.print("T:BRAK");
  } else {
    uint16_t tempColor = ST77XX_GREEN;
    if (tempC >= 55.0) tempColor = ST77XX_RED;
    else if (tempC >= 40.0) tempColor = ST77XX_YELLOW;

    char tBuf[16];
    snprintf(tBuf, sizeof(tBuf), "T:%4.1fC", tempC);
    tft.setTextColor(tempColor);
    tft.setTextSize(2);
    tft.print(tBuf);
  }
}

void updateNetworkBar(String text, uint16_t color) {
  tft.fillRect(0, 302, 240, 18, ST77XX_BLACK);
  tft.setTextWrap(false);
  tft.setCursor(6, 306);
  tft.setTextColor(color);
  tft.setTextSize(1);
  tft.print(text);
}

void updateTelemetry() {
  unsigned long now = millis();
  if (!tempConversionStarted && (now - lastTelemetryTime >= 1200)) {
    tempSensors.requestTemperatures();
    tempConversionStarted = true;
    lastTelemetryTime = now;
  } else if (tempConversionStarted && (now - lastTelemetryTime >= 800)) {
    tempConversionStarted = false;
    uint32_t mvSum = 0;
    for (int i = 0; i < 8; i++) {
      mvSum += analogReadMilliVolts(VOLTAGE_ADC_PIN);
    }
    float pinVoltage = (mvSum / 8.0) / 1000.0;
    currentSupplyVoltage = pinVoltage * VOLTAGE_DIVIDER_RATIO * VOLTAGE_CALIBRATION_FACTOR;
    currentTempC = tempSensors.getTempCByIndex(0);
    updateTelemetryDisplay(currentSupplyVoltage, currentTempC);
  }
}

String getModeName(byte modeByte) {
  switch (modeByte) {
    case 0x00: return "LSB"; case 0x01: return "USB"; case 0x02: return "CW";
    case 0x03: return "CW-R"; case 0x04: return "AM"; case 0x08: return "FM";
    case 0x0A: return "DIG"; case 0x0C: return "PKT"; default: return "INNY";
  }
}

// ================= PROCEDURA ŁĄCZENIA Z WI-FI =================
void connectToConfiguredWiFi() {
  server.stop();
  WiFi.disconnect(true, true);
  delay(200);

  if (forceApMode || savedSsid.length() == 0) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    String apInfo = "AP: " + WiFi.softAPIP().toString() + " (" + String(AP_SSID) + ")";
    updateNetworkBar(apInfo, ST77XX_CYAN);
    updateTunerStatus("GOTOWY (FC20)", "PTT: OFF", ST77XX_GREEN);
    server.begin();
    return;
  }

  updateTunerStatus("LACZENIE WIFI..", "PTT: OFF", ST77XX_YELLOW);
  updateNetworkBar("NET: LACZENIE Z " + savedSsid, ST77XX_YELLOW);

  WiFi.mode(WIFI_STA);
  esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_15dBm);
  WiFi.begin(savedSsid.c_str(), savedPass.c_str());

  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 15000) {
    delay(250);
  }

  if (WiFi.status() == WL_CONNECTED) {
    MDNS.end();
    MDNS.begin("fc20-sp2gto");
    String ipStr = "STA: " + WiFi.localIP().toString();
    updateNetworkBar(ipStr, ST77XX_GREEN);
    updateTunerStatus("GOTOWY (FC20)", "PTT: OFF", ST77XX_GREEN);
  } else {
    String errText = "ST:" + String(WiFi.status()) + " RSN:" + String(lastWifiReason);
    updateNetworkBar("BLAD (" + errText + ") -> AP", ST77XX_RED);
    delay(3000);

    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    String apInfo = "AP: " + WiFi.softAPIP().toString() + " (" + String(AP_SSID) + ")";
    updateNetworkBar(apInfo, ST77XX_CYAN);
    updateTunerStatus("GOTOWY (FC20)", "PTT: OFF", ST77XX_GREEN);
  }

  server.begin();
}

// ================= MENU SKANOWANIA I WYBORU SIECI WI-FI =================
void runWiFiConfigMenu() {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 240, 38, ST77XX_DARKBLUE);
  tft.drawRect(0, 0, 240, 38, ST77XX_CYAN);
  tft.setCursor(16, 11);
  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(2);
  tft.print("KONFIGURACJA WI-FI");

  tft.setCursor(15, 60);
  tft.setTextColor(ST77XX_YELLOW);
  tft.setTextSize(2);
  tft.print("Skanowanie sieci...");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  int n = WiFi.scanNetworks();

  // Budowanie listy opcji: [TRYB AP], znalezione sieci (max 10), [ANULUJ / WYJSCIE]
  int maxNets = (n > 10) ? 10 : (n < 0 ? 0 : n);
  int totalItems = maxNets + 2;
  String itemLabels[12];
  String itemSsids[12];

  itemLabels[0] = "[TRYB AP: SP2GTO]";
  itemSsids[0]  = "__AP__";

  for (int i = 0; i < maxNets; i++) {
    String s = WiFi.SSID(i);
    int rssi = WiFi.RSSI(i);
    itemSsids[i + 1] = s;
    if (s.length() > 13) s = s.substring(0, 12) + ".";
    itemLabels[i + 1] = s + " (" + String(rssi) + ")";
  }

  itemLabels[totalItems - 1] = "[ANULUJ / POWROT]";
  itemSsids[totalItems - 1]  = "__EXIT__";

  int selectedIdx = 0;
  int lastDrawnIdx = -1;

  // Rysowanie stopki z instrukcją
  tft.fillRect(0, 40, 240, 280, ST77XX_BLACK);
  tft.drawFastHLine(0, 278, 240, ST77XX_GRAY);
  tft.setCursor(6, 286);
  tft.setTextColor(ST77XX_GRAY);
  tft.setTextSize(1);
  tft.print("OBROT: Wybor | KLIK: Dalej");
  tft.setCursor(6, 302);
  tft.print("TUNE: Anuluj i wroc");

  noInterrupts();
  encDelta = 0;
  interrupts();

  while (true) {
    // Wyjście przyciskiem TUNE
    if (digitalRead(TUNE_BTN_PIN) == LOW) {
      delay(50);
      while (digitalRead(TUNE_BTN_PIN) == LOW) delay(10);
      WiFi.scanDelete();
      redrawFullMainScreen();
      connectToConfiguredWiFi();
      return;
    }

    // Obsługa enkodera
    noInterrupts();
    int steps = encDelta / 4;
    if (steps != 0) encDelta %= 4;
    interrupts();

    if (steps != 0) {
      selectedIdx += steps;
      if (selectedIdx < 0) selectedIdx = totalItems - 1;
      if (selectedIdx >= totalItems) selectedIdx = 0;
    }

    // Przerysowanie listy przy zmianie pozycji
    if (selectedIdx != lastDrawnIdx) {
      lastDrawnIdx = selectedIdx;
      int startRow = (selectedIdx / 7) * 7;
      for (int row = 0; row < 7; row++) {
        int idx = startRow + row;
        int y = 48 + row * 31;
        tft.fillRect(4, y, 232, 27, (idx == selectedIdx) ? ST77XX_BLUE : ST77XX_BLACK);
        if (idx < totalItems) {
          tft.setCursor(10, y + 6);
          tft.setTextColor((idx == selectedIdx) ? ST77XX_WHITE : ST77XX_CYAN);
          tft.setTextSize(2);
          tft.setTextWrap(false);
          tft.print(itemLabels[idx]);
        }
      }
    }

    // Zatwierdzenie wyboru krótkim wciśnięciem enkodera
    if (digitalRead(ENC_SW_PIN) == LOW) {
      delay(50);
      if (digitalRead(ENC_SW_PIN) == LOW) {
        while (digitalRead(ENC_SW_PIN) == LOW) delay(10);

        String chosen = itemSsids[selectedIdx];
        WiFi.scanDelete();

        if (chosen == "__EXIT__") {
          redrawFullMainScreen();
          connectToConfiguredWiFi();
          return;
        } else if (chosen == "__AP__") {
          forceApMode = true;
          preferences.putBool("forceAp", true);
          redrawFullMainScreen();
          connectToConfiguredWiFi();
          return;
        } else {
          // Przejdź do wpisywania hasła dla wybranej sieci
          String newPass = runPasswordInputScreen(chosen);
          if (newPass != "__CANCEL__") {
            savedSsid = chosen;
            savedPass = newPass;
            forceApMode = false;
            preferences.putString("wifiSsid", savedSsid);
            preferences.putString("wifiPass", savedPass);
            preferences.putBool("forceAp", false);
          }
          redrawFullMainScreen();
          connectToConfiguredWiFi();
          return;
        }
      }
    }
    delay(15);
  }
}

// ================= EKRAN WPISYWANIA HASŁA ENKODEREM =================
String runPasswordInputScreen(String targetSsid) {
  // Zestaw dostępnych znaków + symbole sterujące na początku:
  // Indeks 0: [OK] (Zapisz), Indeks 1: [<-] (Kasuj znak), dalej ASCII
  const char charset[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!@#$%^&*()-_=+.";
  const int charsetLen = sizeof(charset) - 1;
  const int totalOptions = charsetLen + 2; // 0=[OK], 1=[<-], 2..=znaki

  String password = (targetSsid == savedSsid) ? savedPass : "";
  int charIdx = 2; // Start na literze 'a'
  int lastCharIdx = -1;
  bool passChanged = true;

  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 240, 38, ST77XX_DARKBLUE);
  tft.drawRect(0, 0, 240, 38, ST77XX_CYAN);
  tft.setCursor(12, 11);
  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(2);
  tft.print("HASLO WI-FI");

  tft.setCursor(8, 48);
  tft.setTextColor(ST77XX_GRAY);
  tft.setTextSize(1);
  tft.print("SIEC: " + targetSsid);

  // Ramka podglądu wpisywanego hasła
  tft.drawRect(6, 65, 228, 36, ST77XX_WHITE);

  // Instrukcja obsługi na dole
  tft.drawFastHLine(0, 250, 240, ST77XX_GRAY);
  tft.setCursor(6, 258);
  tft.setTextColor(ST77XX_GRAY);
  tft.setTextSize(1);
  tft.print("OBROT: Wybor znaku / [OK] / [<-]");
  tft.setCursor(6, 274);
  tft.print("KROTKI KLIK: Wstaw znak");
  tft.setCursor(6, 290);
  tft.print("DLUGI KLIK (>1.5s): Zapisz i polacz");
  tft.setCursor(6, 306);
  tft.print("TUNE: Anuluj");

  noInterrupts();
  encDelta = 0;
  interrupts();

  while (true) {
    // Anulowanie przyciskiem TUNE
    if (digitalRead(TUNE_BTN_PIN) == LOW) {
      delay(50);
      while (digitalRead(TUNE_BTN_PIN) == LOW) delay(10);
      return "__CANCEL__";
    }

    // Obrót enkodera
    noInterrupts();
    int steps = encDelta / 4;
    if (steps != 0) encDelta %= 4;
    interrupts();

    if (steps != 0) {
      charIdx += steps;
      if (charIdx < 0) charIdx = totalOptions - 1;
      if (charIdx >= totalOptions) charIdx = 0;
    }

    // Odświeżenie pola wpisanego hasła
    if (passChanged) {
      passChanged = false;
      tft.fillRect(10, 69, 220, 28, ST77XX_BLACK);
      tft.setCursor(12, 75);
      tft.setTextColor(ST77XX_GREEN);
      tft.setTextSize(2);
      tft.setTextWrap(false);
      String dispPass = password;
      if (dispPass.length() > 17) {
        dispPass = ".." + dispPass.substring(dispPass.length() - 15);
      }
      tft.print(dispPass + "_");
    }

    // Odświeżenie dużego podglądu aktualnie wybranego znaku
    if (charIdx != lastCharIdx) {
      lastCharIdx = charIdx;
      tft.fillRect(50, 125, 140, 80, ST77XX_DARKBLUE);
      tft.drawRect(50, 125, 140, 80, ST77XX_CYAN);

      if (charIdx == 0) {
        tft.setCursor(74, 152);
        tft.setTextColor(ST77XX_GREEN);
        tft.setTextSize(3);
        tft.print("[OK]");
      } else if (charIdx == 1) {
        tft.setCursor(74, 152);
        tft.setTextColor(ST77XX_RED);
        tft.setTextSize(3);
        tft.print("[<-]");
      } else {
        char c = charset[charIdx - 2];
        tft.setCursor(108, 146);
        tft.setTextColor(ST77XX_YELLOW);
        tft.setTextSize(5);
        tft.print(c);
      }
    }

    // Obsługa wciśnięcia enkodera (krótkie vs długie)
    if (digitalRead(ENC_SW_PIN) == LOW) {
      delay(40);
      if (digitalRead(ENC_SW_PIN) == LOW) {
        unsigned long pressStart = millis();
        bool longPressTriggered = false;

        while (digitalRead(ENC_SW_PIN) == LOW) {
          if (millis() - pressStart > 1500) {
            longPressTriggered = true;
            break;
          }
          delay(10);
        }

        if (longPressTriggered) {
          // Długie wciśnięcie -> zapisz i wyjdź
          while (digitalRead(ENC_SW_PIN) == LOW) delay(10);
          return password;
        } else {
          // Krótkie wciśnięcie -> wykonaj akcję wybranego pola
          if (charIdx == 0) {
            return password; // Wybrano [OK]
          } else if (charIdx == 1) {
            if (password.length() > 0) {
              password.remove(password.length() - 1);
              passChanged = true;
            }
          } else {
            if (password.length() < 63) {
              password += charset[charIdx - 2];
              passChanged = true;
            }
          }
        }
      }
    }
    delay(15);
  }
}

// ================= OBSŁUGA SERWERA WWW / PWA =================
void handleRoot() { server.send_P(200, "text/html", INDEX_HTML); }
void handleManifest() { server.send_P(200, "application/manifest+json", MANIFEST_JSON); }
void handleIconSvg() { server.send_P(200, "image/svg+xml", ICON_SVG); }

void handleApiStatus() {
  String json = "{";
  json += "\"freq\":" + String(currentFreqKHz) + ",";
  json += "\"cat\":" + String(isCatActive ? "true" : "false") + ",";
  json += "\"source\":\"" + webSourceStr + "\",";
  json += "\"status\":\"" + webTunerStatus + "\",";
  json += "\"ptt\":" + String(isPttOn ? "true" : "false") + ",";
  json += "\"volt\":" + String(currentSupplyVoltage, 1) + ",";
  json += "\"temp\":" + String(currentTempC, 1);
  json += "}";
  server.send(200, "application/json", json);
}

void handleApiFreq() {
  if (isCatActive) {
    server.send(409, "text/plain", "CAT Active");
    return;
  }
  if (server.hasArg("val")) {
    unsigned long newFreq = server.arg("val").toInt();
    if (newFreq >= 1800 && newFreq <= 54000) {
      currentFreqKHz = newFreq;
      lastSentFreqKHz = currentFreqKHz;
      updateFrequencyDisplay(currentFreqKHz);
      setStatusLeds(false, false);
      sendTunerCommand(0xF1, currentFreqKHz);
      updateTunerStatus("PAMIEC PASMA", "PTT: OFF", ST77XX_YELLOW);
      preferences.putULong("lastFreq", currentFreqKHz);
    }
  }
  server.send(200, "text/plain", "OK");
}

void handleApiTune() {
  if (!server.hasArg("pin") || server.arg("pin") != WEB_TUNE_PIN) {
    server.send(403, "text/plain", "Invalid PIN");
    return;
  }
  server.send(200, "text/plain", "TUNING");
  if (currentFreqKHz >= 1800 && currentFreqKHz <= 54000) {
    startTuningSequence(currentFreqKHz);
  }
}

// ================= SETUP I LOOP =================
void setup() {
  Serial.begin(115200);

  pinMode(PTT_RELAY_PIN, OUTPUT);
  digitalWrite(PTT_RELAY_PIN, LOW);
  pinMode(LED_GREEN_PIN, OUTPUT);
  pinMode(LED_RED_PIN, OUTPUT);
  setStatusLeds(false, false);

  pinMode(TUNE_BTN_PIN, INPUT_PULLUP);
  pinMode(ENC_CLK_PIN, INPUT_PULLUP);
  pinMode(ENC_DT_PIN, INPUT_PULLUP);
  pinMode(ENC_SW_PIN, INPUT_PULLUP);

  encOldState = (digitalRead(ENC_CLK_PIN) << 1) | digitalRead(ENC_DT_PIN);
  attachInterrupt(digitalPinToInterrupt(ENC_CLK_PIN), readEncoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_DT_PIN), readEncoderISR, CHANGE);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  tempSensors.begin();
  tempSensors.setResolution(10);
  tempSensors.setWaitForConversion(false);

  preferences.begin("fc20-tuner", false);
  unsigned long savedFreq = preferences.getULong("lastFreq", 14200);
  currentFreqKHz = (savedFreq >= 1800 && savedFreq <= 54000) ? savedFreq : 14200;

  savedSsid   = preferences.getString("wifiSsid", DEFAULT_WIFI_SSID);
  savedPass   = preferences.getString("wifiPass", DEFAULT_WIFI_PASSWORD);
  forceApMode = preferences.getBool("forceAp", false);

  tft.init(240, 320);
  tft.setRotation(0);

  showSplashScreen();
  drawInterfaceStatic();

  updateFrequencyDisplay(currentFreqKHz);
  updateManualStatusLine();

  WiFi.onEvent(onWiFiEvent);

  server.on("/", handleRoot);
  server.on("/manifest.json", handleManifest);
  server.on("/icon.svg", handleIconSvg);
  server.on("/api/status", handleApiStatus);
  server.on("/api/freq", handleApiFreq);
  server.on("/api/tune", handleApiTune);

  connectToConfiguredWiFi();

  Serial1.begin(4800, SERIAL_8N1, TUNER_RX_PIN, TUNER_TX_PIN);
  pinMode(TUNER_RX_PIN, INPUT_PULLUP);
  Serial2.begin(9600, SERIAL_8N2, SNIFF_RADIO_TX_PIN, -1);
}

void loop() {
  server.handleClient();
  sniffRadioLine();

  if (isCatActive && (millis() - lastCatActivityTime > CAT_TIMEOUT_MS)) {
    isCatActive = false;
    currentModeCode = 0xFF;
    updateManualStatusLine();
  }

  // Obsługa enkodera: krótkie wciśnięcie zmienia krok (gdy brak CAT),
  // długie wciśnięcie (> 1.5s) otwiera menu konfiguracji Wi-Fi (zawsze dostępne!)
  handleManualEncoder();

  if (Serial1.available()) {
    handleTunerResponse(Serial1.read());
  }

  if (digitalRead(TUNE_BTN_PIN) == LOW) {
    delay(50);
    if (digitalRead(TUNE_BTN_PIN) == LOW) {
      if (currentFreqKHz >= 1800 && currentFreqKHz <= 54000) {
        startTuningSequence(currentFreqKHz);
      } else {
        updateTunerStatus("ZLY ZAKRES!", "PTT: OFF", ST77XX_RED);
      }
      while (digitalRead(TUNE_BTN_PIN) == LOW) delay(10);
    }
  }

  updateTelemetry();
}

void sniffRadioLine() {
  while (Serial2.available()) {
    byte b = Serial2.read();
    unsigned long now = millis();
    if (now - lastRadioByteTime > 40) radioBufIdx = 0;
    lastRadioByteTime = now;

    if (radioBufIdx < 5) radioBuf[radioBufIdx++] = b;
    if (radioBufIdx == 5) {
      radioBufIdx = 0;
      parseRadioStatusFrame(radioBuf);
    }
  }
}

void parseRadioStatusFrame(byte* buf) {
  for (int i = 0; i < 4; i++) {
    if (((buf[i] >> 4) > 9) || ((buf[i] & 0x0F) > 9)) return;
  }
  byte modeByte = buf[4];
  if (modeByte != 0x00 && modeByte != 0x01 && modeByte != 0x02 && 
      modeByte != 0x03 && modeByte != 0x04 && modeByte != 0x08 && 
      modeByte != 0x0A && modeByte != 0x0C) return;

  unsigned long d1 = bcdToDec(buf[0]);
  unsigned long d2 = bcdToDec(buf[1]);
  unsigned long d3 = bcdToDec(buf[2]);
  unsigned long decodedKHz = (d1 * 10000UL) + (d2 * 100UL) + d3;

  if (decodedKHz >= 1800 && decodedKHz <= 54000) {
    lastCatActivityTime = millis();
    isCatActive = true;

    if (modeByte != currentModeCode) {
      currentModeCode = modeByte;
      webSourceStr = "CAT (" + getModeName(modeByte) + ")";
      updateSourceDisplay("CAT SNIFF (PC)", "MODE: " + getModeName(modeByte), ST77XX_GREEN);
    }

    if (decodedKHz != currentFreqKHz) {
      currentFreqKHz = decodedKHz;
      updateFrequencyDisplay(currentFreqKHz);
    }

    if (abs((long)currentFreqKHz - (long)lastSentFreqKHz) >= 10) {
      lastSentFreqKHz = currentFreqKHz;
      setStatusLeds(false, false);
      sendTunerCommand(0xF1, currentFreqKHz);
      updateTunerStatus("PAMIEC PASMA", "PTT: OFF", ST77XX_YELLOW);
    }
  }
}

void handleManualEncoder() {
  // Rozróżnienie krótkiego wciśnięcia (zmiana kroku) i długiego wciśnięcia (menu Wi-Fi)
  if (digitalRead(ENC_SW_PIN) == LOW) {
    delay(40);
    if (digitalRead(ENC_SW_PIN) == LOW) {
      unsigned long pressStart = millis();
      bool longPress = false;

      while (digitalRead(ENC_SW_PIN) == LOW) {
        if (millis() - pressStart > 1500) {
          longPress = true;
          break;
        }
        delay(10);
      }

      if (longPress) {
        while (digitalRead(ENC_SW_PIN) == LOW) delay(10);
        runWiFiConfigMenu();
        return;
      } else if (!isCatActive) {
        stepIndex = (stepIndex + 1) % 3;
        updateManualStatusLine();
      }
    }
  }

  // Jeśli CAT jest aktywny, ignoruj obrót pokrętła enkodera
  if (isCatActive) {
    noInterrupts();
    encDelta = 0;
    interrupts();
    return;
  }

  noInterrupts();
  int steps = encDelta / 4;
  if (steps != 0) encDelta %= 4;
  interrupts();

  if (steps != 0) {
    long newFreq = (long)currentFreqKHz + ((long)steps * (long)stepSizes[stepIndex]);
    if (newFreq < 1800) newFreq = 1800;
    if (newFreq > 54000) newFreq = 54000;

    if ((unsigned long)newFreq != currentFreqKHz) {
      currentFreqKHz = (unsigned long)newFreq;
      updateFrequencyDisplay(currentFreqKHz);
      setStatusLeds(false, false);
      lastEncoderMoveTime = millis();
      encoderPendingUpdate = true;
      flashPendingSave = true;
    }
  }

  if (encoderPendingUpdate && (millis() - lastEncoderMoveTime >= 400)) {
    encoderPendingUpdate = false;
    if (currentFreqKHz != lastSentFreqKHz) {
      lastSentFreqKHz = currentFreqKHz;
      sendTunerCommand(0xF1, currentFreqKHz);
      updateTunerStatus("PAMIEC PASMA", "PTT: OFF", ST77XX_YELLOW);
    }
  }

  if (flashPendingSave && (millis() - lastEncoderMoveTime >= 2000)) {
    flashPendingSave = false;
    preferences.putULong("lastFreq", currentFreqKHz);
  }
}

void updateManualStatusLine() {
  String stepStr = (stepSizes[stepIndex] == 10) ? "10 kHz" : ((stepSizes[stepIndex] == 100) ? "100 kHz" : "1 MHz");
  webSourceStr = "MANUAL";
  updateSourceDisplay("MANUAL (ENK.)", "KROK: " + stepStr, ST77XX_YELLOW);
}

void handleTunerResponse(byte response) {
  if (response == 0xA1) {
    digitalWrite(PTT_RELAY_PIN, LOW);
    setStatusLeds(true, false);
    updateTunerStatus("ZESTROJONO!", "PTT: OFF [SWR OK]", ST77XX_GREEN);
  } 
  else if (response == 0xA2) {
    digitalWrite(PTT_RELAY_PIN, LOW);
    setStatusLeds(false, true);
    updateTunerStatus("BLAD SWR!", "PTT: OFF [SPRAWDZ]", ST77XX_RED);
  } 
  else if (response == 0xB0) {
    updateTunerStatus("BRAK NOSNEJ!", "PTT: ON", ST77XX_YELLOW);
  }
}

void sendTunerCommand(byte command, unsigned long freqKHz) {
  byte mhz = freqKHz / 1000;
  byte khz = (freqKHz % 1000) / 10;
  Serial1.write((byte)0xFF);
  delay(50);
  Serial1.write(command);
  Serial1.write(decToBcd(mhz));
  Serial1.write(decToBcd(khz));
}

void startTuningSequence(unsigned long freqKHz) {
  setStatusLeds(false, false);
  updateTunerStatus("STROJENIE...", "PTT: ON", ST77XX_YELLOW);

  digitalWrite(PTT_RELAY_PIN, HIGH);
  delay(200);
  sendTunerCommand(0xF2, freqKHz);

  unsigned long tuneStart = millis();
  while (millis() - tuneStart < 6000) {
    server.handleClient();
    if (Serial1.available()) {
      byte resp = Serial1.read();
      handleTunerResponse(resp);
      if (resp == 0xA1 || resp == 0xA2) return;
    }
  }

  digitalWrite(PTT_RELAY_PIN, LOW);
  setStatusLeds(false, true);
  updateTunerStatus("TIMEOUT!", "PTT: OFF [BRAK ODP]", ST77XX_RED);
}
