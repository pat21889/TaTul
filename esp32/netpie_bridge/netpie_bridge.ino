// ESP32-S3 step 2: STM32 -> (UART) -> ESP32 -> (WiFi, MQTT) -> NETPIE
//
// UART wiring is the same as uart_test:
//   ESP32 GPIO18 (RX) <- STM32 PA11 (TX),  ESP32 GPIO17 (TX) -> STM32 PA12 (RX),  GND to GND
//
// Needs the "PubSubClient" library (by Nick O'Leary): Arduino IDE -> Library Manager.
// Copy secrets.example.h to secrets.h and fill it in first.
//
// Handy test with no STM32: type a line such as   EVT,FALL   in the Serial Monitor
// (line ending = Newline). It is handled exactly like a line from the STM32.

#include <WiFi.h>
#include <PubSubClient.h>
#include "secrets.h"

#define STM_RX_PIN 18
#define STM_TX_PIN 17

static const char     *MQTT_HOST = "mqtt.netpie.io";
static const uint16_t  MQTT_PORT = 1883;

WiFiClient   wifiClient;
PubSubClient mqtt(wifiClient);

String   stmBuf, usbBuf;
String   state = "NORMAL";     // NORMAL / SUSPECT / ALERT (same names as the STM32)
String   lastEvent = "BOOT";
uint32_t uptimeS = 0;          // STM32 uptime from its heartbeat
uint32_t fallCount = 0;
int32_t  accelMg = 0, gyroDps = 0;   // peak values from the last TEL line
uint32_t kyHits = 0;           // KY-002 hits in the last interval
uint32_t lastTelMs = 0;
uint32_t lastWifiTry = 0, lastMqttTry = 0;
bool     pending = true;       // something has not been published yet

// Send the current status to the NETPIE "shadow" (the device's stored data).
void publishShadow() {
  if (!mqtt.connected()) { pending = true; return; }
  char msg[220];
  snprintf(msg, sizeof msg,
           "{\"data\":{\"state\":\"%s\",\"last_event\":\"%s\",\"uptime_s\":%lu,\"fall_count\":%lu,\"wifi_rssi\":%d,\"accel_mg\":%ld,\"gyro_dps\":%ld,\"ky_hits\":%lu}}",
           state.c_str(), lastEvent.c_str(), (unsigned long)uptimeS, (unsigned long)fallCount, WiFi.RSSI(),
           (long)accelMg, (long)gyroDps, (unsigned long)kyHits);
  if (mqtt.publish("@shadow/data/update", msg)) {
    Serial.print("-> NETPIE: ");
    Serial.println(msg);
    pending = false;
  } else {
    Serial.println("NETPIE publish failed");
    pending = true;
  }
}

// One complete line from the STM32:  EVT,<name>   or   HB,<STATE>,<seconds>
void handleLine(String l) {
  l.trim();
  if (l.length() == 0) return;
  Serial.print("STM32: ");
  Serial.println(l);

  if (l.startsWith("EVT,")) {
    String e = l.substring(4);
    lastEvent = e;
    if (e == "SUSPECT")                  state = "SUSPECT";
    else if (e == "FALL")              { state = "ALERT"; fallCount++; }
    else if (e == "OK" || e == "BOOT")   state = "NORMAL";
    pending = true;
    publishShadow();                     // events go out immediately
  } else if (l.startsWith("HB,")) {
    int c = l.indexOf(',', 3);
    if (c > 0) {
      state = l.substring(3, c);
      uptimeS = (uint32_t)l.substring(c + 1).toInt();
    }
    if (millis() - lastTelMs > 3000) publishShadow();   // TEL already refreshes the cloud once a second
  } else if (l.startsWith("TEL,")) {
    long a = 0, g = 0, k = 0;
    if (sscanf(l.c_str() + 4, "%ld,%ld,%ld", &a, &g, &k) == 3) {
      accelMg = a; gyroDps = g; kyHits = (uint32_t)k;
      lastTelMs = millis();
      publishShadow();
    }
  }
}

void readLines(Stream &s, String &buf) {
  while (s.available()) {
    char c = (char)s.read();
    if (c == '\r') continue;
    if (c == '\n') { handleLine(buf); buf = ""; }
    else if (buf.length() < 120) buf += c;
  }
}

// Keep WiFi and the MQTT connection alive without blocking the UART reading.
void keepConnected() {
  if (WiFi.status() != WL_CONNECTED) {
    if (lastWifiTry == 0 || millis() - lastWifiTry > 10000) {
      lastWifiTry = millis();
      Serial.println("WiFi: connecting...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
    }
    return;
  }
  if (!mqtt.connected() && millis() - lastMqttTry > 5000) {
    lastMqttTry = millis();
    Serial.print("NETPIE: connecting... ");
    if (mqtt.connect(NETPIE_CLIENT_ID, NETPIE_TOKEN, NETPIE_SECRET)) {
      Serial.println("connected");
      if (pending) publishShadow();
    } else {
      Serial.print("failed, rc=");
      Serial.println(mqtt.state());
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200, SERIAL_8N1, STM_RX_PIN, STM_TX_PIN);
  WiFi.mode(WIFI_STA);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  delay(500);
  Serial.println("ESP32-S3 NETPIE bridge ready");
}

void loop() {
  keepConnected();
  mqtt.loop();
  readLines(Serial1, stmBuf);   // from the STM32
  readLines(Serial, usbBuf);    // typed in the Serial Monitor (for testing)
}
