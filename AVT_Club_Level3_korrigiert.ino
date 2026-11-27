/*
  Carenuity Home Challenge - Level 3
  AVT-Club OLED + WLAN-Steuerung (lokale HTTP-API)
  Board: ESP32-C3
  Display: SSD1306 OLED 64x48 (0.66 Zoll), I2C 0x3C / 0x3D
  SDA = GPIO 8, SCL = GPIO 10 (vorlaeufige Zuordnung)
  VCC = 3V3, GND = GND

  WLAN: AVT-Club
  Passwort: AVTclub1988
  Nach Verbindung auf dem iPad: http://192.168.4.1

  Lokale API:
  GET /api/status
  GET /set?mode=logo
  GET /set?mode=status
  GET /set?message=Hallo
  GET /led?mode=regenbogen|rot|gruen|blau|aus
*/
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>

#define SDA_PIN 8
#define SCL_PIN 10
#define OLED_ADDR 0x3C  // bei Bedarf automatische Erkennung 0x3D

// Urspruenglicher RGB-Farbverlauf: 1 WS2812 an GPIO7
#define LED_PIN 7
#define LED_ANZAHL 1
#define LED_INTERVAL_MS 100

const char* WLAN_NAME = "AVT-Club";
const char* WLAN_PASSWORT = "AVTclub1988";

U8G2_SSD1306_64X48_ER_F_HW_I2C display(U8G2_R0, U8X8_PIN_NONE);
WebServer web(80);
Adafruit_NeoPixel led(LED_ANZAHL, LED_PIN, NEO_GRB + NEO_KHZ800);

// RGB-LED: Regenbogen, feste Farben oder aus.
enum LedModus { REGENBOGEN, ROT, GRUEN, BLAU, AUS };
LedModus ledModus = REGENBOGEN;
uint8_t regenbogenSchritt = 0;
unsigned long letzteLedZeit = 0;
bool oledBereit = false;

// Regenbogen-Farben berechnen
uint32_t regenbogen(byte position) {
  position = 255 - position;

  if (position < 85) {
    return led.Color(
      255 - position * 3,
      0,
      position * 3
    );
  }

  if (position < 170) {
    position -= 85;
    return led.Color(
      0,
      position * 3,
      255 - position * 3
    );
  }

  position -= 170;

  return led.Color(
    position * 3,
    255 - position * 3,
    0
  );
}

const char* ledModusName() {
  switch (ledModus) {
    case REGENBOGEN: return "regenbogen";
    case ROT: return "rot";
    case GRUEN: return "gruen";
    case BLAU: return "blau";
    default: return "aus";
  }
}

void aktualisiereLed() {
  // Ohne delay(): Die Webseite bleibt jederzeit erreichbar.
  if (ledModus != REGENBOGEN) return;
  unsigned long jetzt = millis();
  if (jetzt - letzteLedZeit >= LED_INTERVAL_MS) {
    letzteLedZeit = jetzt;
    led.setPixelColor(0, regenbogen(regenbogenSchritt));
    led.show();
    regenbogenSchritt++; // uint8_t springt automatisch von 255 auf 0
  }
}

void setzeLedModus(LedModus neu) {
  ledModus = neu;
  if (neu == REGENBOGEN) {
    letzteLedZeit = millis() - LED_INTERVAL_MS;
    aktualisiereLed();
    return;
  }
  switch (neu) {
    case ROT:   led.setPixelColor(0, led.Color(255, 0, 0)); break;
    case GRUEN: led.setPixelColor(0, led.Color(0, 255, 0)); break;
    case BLAU:  led.setPixelColor(0, led.Color(0, 0, 255)); break;
    default:    led.clear(); break;
  }
  led.show();
}


enum Ansicht { LOGO, ANZEIGE_STATUS, TEXT };
Ansicht ansicht = LOGO;
String nachricht = "Hallo vom AVT-Club!";
unsigned long letzteAktualisierung = 0;

// Original-AVT-Club-Hasenlogo, verkleinert auf 60x48 Pixel; XBM-LSB-Format.
// So bleibt das Seitenverhaeltnis fast erhalten, mit 2 Pixel Rand.
const uint8_t AVT_LOGO[] PROGMEM = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x05,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x04, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x1C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x1C,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0xB0, 0x16, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x02, 0x89, 0x56, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0xCD, 0x03,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xAE, 0x38, 0x00, 0x00, 0x70, 0x00, 0x00,
  0x40, 0x9E, 0x00, 0x40, 0x00, 0x3C, 0x00, 0x00, 0x20, 0x1F, 0x00, 0x20,
  0x00, 0x18, 0x00, 0x00, 0x20, 0x00, 0x00, 0x02, 0x80, 0x08, 0x00, 0x00,
  0x40, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x04, 0x00, 0x00, 0x00, 0x80, 0x01, 0x40, 0xE0, 0x02, 0x00, 0x00,
  0x00, 0x00, 0x04, 0xA0, 0x60, 0x01, 0x00, 0x00, 0x00, 0x00, 0x06, 0xB0,
  0x79, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xCA, 0x4C, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x04, 0xC7, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x94, 0xC1,
  0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x80, 0x07, 0x00, 0x9C, 0x03,
  0x00, 0x00, 0x20, 0xC0, 0x07, 0x00, 0xF2, 0x04, 0x20, 0x00, 0x00, 0x38,
  0x04, 0x00, 0xD2, 0x02, 0x76, 0x00, 0x98, 0x3F, 0x0C, 0x00, 0xDE, 0x03,
  0x4E, 0x00, 0x8C, 0x89, 0x8F, 0x3D, 0x73, 0x06, 0x7A, 0x00, 0x80, 0x81,
  0x1C, 0x00, 0x7B, 0x03, 0x22, 0x00, 0x8E, 0x38, 0x7C, 0x1C, 0x8E, 0x01,
  0x3E, 0x00, 0x00, 0x18, 0xCA, 0x00, 0x00, 0x00, 0x18, 0x00, 0x60, 0xFF,
  0x0D, 0x01, 0x00, 0x00, 0x00, 0x00, 0x98, 0xF1, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x06, 0x04, 0x73, 0x28, 0x00, 0x00, 0x00, 0x00, 0x1A, 0xC4, 0xDF,
  0xFF, 0x0C, 0x00, 0x00, 0x00, 0x17, 0xFC, 0xC7, 0xEF, 0x0B, 0x00, 0x00,
  0x00, 0x2E, 0x66, 0xC1, 0xC3, 0x0D, 0x00, 0x00, 0x00, 0x2A, 0x96, 0x80,
  0xFF, 0x1B, 0x00, 0x00, 0x00, 0x2C, 0x4E, 0xF0, 0xE7, 0x0F, 0x00, 0x00,
  0x00, 0x24, 0x26, 0xC8, 0xE7, 0x0F, 0x00, 0x00, 0x00, 0x24, 0x36, 0xBC,
  0x6B, 0x07, 0x00, 0x00, 0x00, 0x28, 0x1A, 0xF0, 0xEF, 0x03, 0x00, 0x00,
  0x00, 0x08, 0x08, 0xA0, 0x9B, 0x01, 0x00, 0x00, 0x00, 0x08, 0x09, 0xB8,
  0x19, 0x05, 0x00, 0x00, 0x00, 0x48, 0x02, 0xA8, 0x9F, 0x0F, 0x00, 0x00,
  0x00, 0x40, 0x0A, 0x08, 0x86, 0x05, 0x00, 0x00, 0x00, 0x50, 0x13, 0x04,
  0x0B, 0x04, 0x00, 0x00, 0x00, 0x88, 0xE6, 0x07, 0x49, 0x02, 0x00, 0x00,
  0x00, 0x68, 0x00, 0xFE, 0xC5, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x38, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

const char STARTSEITE[] PROGMEM = R"HTML(
<!doctype html><html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AVT-Club - Level 3</title>
<style>
body{font-family:system-ui,Arial,sans-serif;max-width:440px;margin:30px auto;
background:#101820;color:white;padding:18px;text-align:center}
h1{margin-bottom:4px}p{color:#d4e1e6}button{font-size:17px;border:0;
padding:14px 16px;margin:6px;border-radius:12px;background:#27c8b7;
color:#10232a;font-weight:700;cursor:pointer}input{font-size:17px;
padding:12px;border-radius:10px;border:1px solid #aaa;max-width:90%}
small{color:#9bb}a{color:#7ee7d9}
</style></head><body>
<h1>AVT-Club</h1><p>Home Challenge - Level 3</p>
<p>OLED 64x48 + RGB direkt vom iPad steuern.</p>
<form action="/set" method="get">
<button name="mode" value="logo">Hasenlogo</button>
<button name="mode" value="status">WLAN-Status</button>
</form>
<form action="/set" method="get">
<p>Eigene Nachricht auf dem OLED:</p>
<input name="message" maxlength="25" placeholder="Dein Text" required>
<p><button type="submit">Text anzeigen</button></p>
</form>
<h2>RGB-LED</h2>
<p>Der Regenbogen aus deinem Farbverlauf-Programm laeuft automatisch.</p>
<form action="/led" method="get">
<button name="mode" value="regenbogen">Regenbogen</button>
<button name="mode" value="rot">Rot</button>
<button name="mode" value="gruen">Gruen</button>
<button name="mode" value="blau">Blau</button>
<button name="mode" value="aus">Aus</button>
</form>
<p><a href="/api/status">API-Status (JSON)</a></p>
<small>ESP32-C3 &middot; OLED 64x48 &middot; WLAN-API</small>
</body></html>
)HTML";

void bildLogo() {
  if (!oledBereit) return;
  display.clearBuffer();
  display.drawXBMP(2, 0, 60, 48, AVT_LOGO);
  display.sendBuffer();
}

void bildStatus() {
  if (!oledBereit) return;
  display.clearBuffer();
  display.setFont(u8g2_font_4x6_tr);
  display.drawStr(0, 6, "AVT-Club L3");
  display.drawHLine(0, 8, 64);
  display.drawStr(0, 16, "WLAN aktiv");
  display.drawStr(0, 24, "192.168.4.1");
  char zeile[22];
  snprintf(zeile, sizeof(zeile), "Clients: %u", (unsigned)WiFi.softAPgetStationNum());
  display.drawStr(0, 32, zeile);
  snprintf(zeile, sizeof(zeile), "RGB: %.11s", ledModusName());
  display.drawStr(0, 40, zeile);
  display.sendBuffer();
}

void bildText() {
  if (!oledBereit) return;
  display.clearBuffer();
  display.setFont(u8g2_font_4x6_tr);
  display.drawStr(0, 6, "AVT-Club Text");
  display.drawHLine(0, 8, 64);
  // 16 Zeichen pro Zeile passen bei Schriftbreite 4 auf 64 Pixel.
  // Die Webseite begrenzt Eingaben weiterhin auf 25 Zeichen.
  for (int i = 0; i < 3; ++i) {
    String teil = nachricht.substring(i * 16, (i + 1) * 16);
    if (teil.length() == 0) break;
    display.drawStr(0, 17 + i * 10, teil.c_str());
  }
  display.sendBuffer();
}

void zeigeAnsicht() {
  if (ansicht == LOGO) bildLogo();
  else if (ansicht == ANZEIGE_STATUS) bildStatus();
  else bildText();
}

void zurStartseite() {
  web.sendHeader("Location", "/");
  web.send(303, "text/plain", "");
}

void aendereAnzeige() {
  if (web.hasArg("message")) {
    nachricht = web.arg("message");
    nachricht.trim();
    if (nachricht.length() > 25) nachricht = nachricht.substring(0, 25);
    ansicht = TEXT;
  } else if (web.arg("mode") == "status") {
    ansicht = ANZEIGE_STATUS;
  } else {
    ansicht = LOGO;
  }
  zeigeAnsicht();
  zurStartseite();
}

void aendereLed() {
  String m = web.arg("mode");
  if (m == "regenbogen") setzeLedModus(REGENBOGEN);
  else if (m == "rot") setzeLedModus(ROT);
  else if (m == "gruen") setzeLedModus(GRUEN);
  else if (m == "blau") setzeLedModus(BLAU);
  else if (m == "aus") setzeLedModus(AUS);
  else {
    web.send(400, "text/plain", "Unbekannter LED-Modus");
    return;
  }
  if (ansicht == ANZEIGE_STATUS) zeigeAnsicht();
  zurStartseite();
}

void apiStatus() {
  const char* modus = ansicht == LOGO ? "logo" :
                       ansicht == ANZEIGE_STATUS ? "status" : "text";
  String daten = "{\"app\":\"AVT-Club\",\"mode\":\"";
  daten += modus;
  daten += "\",\"led\":\"";
  daten += ledModusName();
  daten += "\",\"clients\":";
  daten += String(WiFi.softAPgetStationNum());
  daten += ",\"uptime_seconds\":";
  daten += String(millis()/1000);
  daten += "}";
  web.send(200, "application/json; charset=utf-8", daten);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("AVT-Club startet...");

  // Funktioniert mit LOLIN C3 Mini: integrierte WS2812 an GPIO 7.
  led.begin();
  led.setBrightness(50);  // Wie in RGB-Farbverlauf.ino
  led.clear();
  led.show();
  setzeLedModus(REGENBOGEN);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);
  Serial.printf("I2C: SDA=GPIO%d SCL=GPIO%d\n", SDA_PIN, SCL_PIN);
  // Beide ueblichen I2C-Adressen des 0.66-Zoll-Displays pruefen.
  uint8_t gefundeneAdresse = 0;
  for (uint8_t adresse : {uint8_t(OLED_ADDR), uint8_t(0x3D)}) {
    Wire.beginTransmission(adresse);
    if (Wire.endTransmission() == 0) {
      Serial.printf("OLED-I2C-Adresse: 0x%02X\n", adresse);
      gefundeneAdresse = adresse;
      break;
    }
  }
  oledBereit = (gefundeneAdresse != 0);
  if (oledBereit) {
    // U8g2 erwartet die 8-Bit-I2C-Adresse, deshalb << 1.
    display.setI2CAddress(gefundeneAdresse << 1);
    display.begin();
    bildLogo();
  } else {
    Serial.println("OLED nicht gefunden (0x3C/0x3D). I2C-Pins, Stromversorgung und Steckkontakt pruefen.");
  }

  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(WLAN_NAME, WLAN_PASSWORT)) {
    Serial.println("WLAN konnte nicht gestartet werden.");
  }

  web.on("/", HTTP_GET, []() {
    web.send_P(200, "text/html; charset=utf-8", STARTSEITE);
  });
  web.on("/set", HTTP_GET, aendereAnzeige);
  web.on("/led", HTTP_GET, aendereLed);
  web.on("/api/status", HTTP_GET, apiStatus);
  web.onNotFound([]() { web.send(404, "text/plain", "Seite nicht gefunden"); });
  web.begin();
  Serial.println("AVT-Club bereit: http://192.168.4.1");
  Serial.println("Hinweis: Dies ist die AVT-Web-App, nicht die Elektrotechnik-Slideshow.");
}

void loop() {
  web.handleClient();
  aktualisiereLed();
  if (ansicht == ANZEIGE_STATUS && millis() - letzteAktualisierung >= 1000) {
    letzteAktualisierung = millis();
    bildStatus();
  }
  delay(2); // Geringe CPU-Last, ohne Blockieren der RGB-Animation.
}
