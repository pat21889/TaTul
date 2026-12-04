// TaTul: ESP32 ส่งค่า MPU6050 / KY-002 / KY-004 เข้า NETPIE 2020 Shadow และรับคำสั่ง LED
//
// ก่อน compile:
//   1. คัดลอก secrets.example.h เป็น secrets.h แล้วใส่ค่า WiFi และ credential ของ device "esp32"
//   2. ติดตั้งไลบรารี: PubSubClient (Nick O'Leary), Adafruit MPU6050
//   3. เลือกบอร์ด ESP32S3 Dev Module หรือ ESP32 Dev Module ให้ตรงกับบอร์ดที่ใช้
//
// ข้อมูลที่ส่ง (ต้องตรงกับหน้าเว็บ ดู README.md หัวข้อ "สิ่งที่ฝั่งบอร์ดต้องทำ"):
//   {"data":{"ax":..,"ay":..,"az":..,"gx":..,"gy":..,"gz":..,"vib":..,"btn":..,"led":..}}

#include <WiFi.h>
#include <Wire.h>
#include <PubSubClient.h>
#include <Adafruit_MPU6050.h>
#include "secrets.h"

// ---------- ขาที่ใช้ (แก้ได้ตามการต่อสายจริง) ----------

#if CONFIG_IDF_TARGET_ESP32S3
const int I2C_SDA = 8;  // MPU6050 SDA
const int I2C_SCL = 9;  // MPU6050 SCL
const int VIB_PIN = 4;  // KY-002 ขา S
const int BTN_PIN = 5;  // KY-004 ขา S
#else                   // ESP32 รุ่นแรก (DevKit V1)
const int I2C_SDA = 21;
const int I2C_SCL = 22;
const int VIB_PIN = 27;
const int BTN_PIN = 26;
#endif

// LED ในตัวบอร์ด: ESP32-S3 DevKitC เป็นไฟ RGB (core จัดการให้ใช้ digitalWrite ได้), ESP32 DevKit อยู่ที่ GPIO 2
// ถ้าไฟในตัวไม่ติด ให้ต่อ LED ภายนอก (อนุกรมตัวต้านทาน 220Ω) แล้วแก้ LED_PIN เป็นขานั้น
#ifdef LED_BUILTIN
const int LED_PIN = LED_BUILTIN;
#else
const int LED_PIN = 2;
#endif

// ---------- NETPIE ----------

const char *MQTT_HOST = "mqtt.netpie.io";
const int MQTT_PORT = 1883;
const char *SHADOW_TOPIC = "@shadow/data/update";
const char *LED_TOPIC = "@msg/led";      // หน้าเว็บส่ง "on" / "off" มาที่นี่
const unsigned long PUBLISH_MS = 2000;   // ส่งค่าเข้า shadow ทุก 2 วินาที
const unsigned long MQTT_RETRY_MS = 5000;

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
Adafruit_MPU6050 mpu;

bool mpuOk = false;
bool ledOn = false;
int btnIdleLevel = HIGH;      // ระดับสัญญาณตอนไม่กดปุ่ม (อ่านตอนเปิดเครื่อง)
bool publishNow = false;      // ส่ง shadow ทันทีในรอบ loop ถัดไป
unsigned long lastPublish = 0;
unsigned long lastMqttTry = 0;

// ---------- KY-002 / KY-004: จำไว้ (latch) ว่าเกิดเหตุการณ์ตั้งแต่ส่งรอบก่อน ----------
// สัญญาณสั้นมาก ถ้าอ่านด้วย digitalRead ตอนจะส่งจะพลาดเกือบหมด จึงใช้ interrupt

volatile bool vibFlag = false;
volatile bool btnFlag = false;

void IRAM_ATTR onVibration() { vibFlag = true; }
void IRAM_ATTR onButton() { btnFlag = true; }

// ---------- LED ----------

void setLed(bool on) {
  ledOn = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
}

// รับข้อความจาก NETPIE (ทำงานภายใน mqtt.loop())
void onMessage(char *topic, byte *payload, unsigned int length) {
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  msg.toLowerCase();
  Serial.printf("MQTT %s: %s\n", topic, msg.c_str());

  if (strcmp(topic, LED_TOPIC) == 0) {
    if (msg == "on") setLed(true);
    else if (msg == "off") setLed(false);
    publishNow = true;  // แจ้งสถานะ LED ใหม่ให้หน้าเว็บเห็นเร็วที่สุด (ไม่ publish ใน callback ตรง ๆ)
  }
}

// ---------- ส่งค่าเข้า shadow ----------

const char *jsonBool(bool v) { return v ? "true" : "false"; }

void publishShadow() {
  bool vib = vibFlag;
  bool btnEvent = btnFlag;
  bool btn = btnEvent || digitalRead(BTN_PIN) != btnIdleLevel;  // กดสั้น ๆ หรือกดค้างอยู่

  char json[256];
  if (mpuOk) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    // ความเร่ง: ไลบรารีให้ m/s² อยู่แล้ว, gyro: ไลบรารีให้ rad/s ต้องแปลงเป็น °/s
    snprintf(json, sizeof(json),
             "{\"data\":{\"ax\":%.2f,\"ay\":%.2f,\"az\":%.2f,"
             "\"gx\":%.1f,\"gy\":%.1f,\"gz\":%.1f,"
             "\"vib\":%s,\"btn\":%s,\"led\":%s}}",
             a.acceleration.x, a.acceleration.y, a.acceleration.z,
             g.gyro.x * RAD_TO_DEG, g.gyro.y * RAD_TO_DEG, g.gyro.z * RAD_TO_DEG,
             jsonBool(vib), jsonBool(btn), jsonBool(ledOn));
  } else {
    // อ่าน MPU6050 ไม่ได้: ส่งเฉพาะค่าอื่น หน้าเว็บจะแสดงความเร่ง/ไจโรเป็น "-"
    snprintf(json, sizeof(json), "{\"data\":{\"vib\":%s,\"btn\":%s,\"led\":%s}}",
             jsonBool(vib), jsonBool(btn), jsonBool(ledOn));
  }

  if (mqtt.publish(SHADOW_TOPIC, json)) {
    // ล้าง latch หลังส่งสำเร็จเท่านั้น ถ้าส่งไม่ได้จะได้ส่งเหตุการณ์นี้ในรอบหน้า
    if (vib) vibFlag = false;
    if (btnEvent) btnFlag = false;
    Serial.println(json);
  } else {
    Serial.println("publish failed");
  }
}

// ---------- เชื่อมต่อ ----------

void connectWiFi() {
  Serial.printf("WiFi: connecting to %s", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');
  }
  Serial.printf("\nWiFi: connected, IP %s\n", WiFi.localIP().toString().c_str());
}

void connectMqtt() {
  Serial.print("NETPIE: connecting... ");
  if (mqtt.connect(NETPIE_CLIENT_ID, NETPIE_TOKEN, NETPIE_SECRET)) {
    Serial.println("connected");
    mqtt.subscribe(LED_TOPIC);  // ต้อง subscribe ใหม่ทุกครั้งที่ต่อติด ไม่ใช่แค่ครั้งแรก
    publishNow = true;
  } else {
    // state 4 = credential ผิด, 5 = ไม่ได้รับอนุญาต (ตรวจ Client ID / Token ของ device esp32)
    Serial.printf("failed, state=%d (retry in %lus)\n", mqtt.state(), MQTT_RETRY_MS / 1000);
  }
}

// ---------- setup / loop ----------

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\nTaTul ESP32 starting");

  pinMode(LED_PIN, OUTPUT);
  setLed(false);

  pinMode(VIB_PIN, INPUT);
  pinMode(BTN_PIN, INPUT);
  btnIdleLevel = digitalRead(BTN_PIN);  // อย่ากดปุ่มค้างตอนเปิดเครื่อง
  attachInterrupt(digitalPinToInterrupt(VIB_PIN), onVibration, CHANGE);
  attachInterrupt(digitalPinToInterrupt(BTN_PIN), onButton, CHANGE);

  Wire.begin(I2C_SDA, I2C_SCL);
  mpuOk = mpu.begin(MPU6050_I2CADDR_DEFAULT, &Wire);
  if (mpuOk) {
    mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    Serial.println("MPU6050: OK");
  } else {
    Serial.println("MPU6050: not found (check SDA/SCL wiring and 3.3V)");
  }

  connectWiFi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) return;  // รอ WiFi ต่อกลับเอง

  if (!mqtt.connected()) {
    if (millis() - lastMqttTry >= MQTT_RETRY_MS || lastMqttTry == 0) {
      lastMqttTry = millis();
      connectMqtt();
    }
    return;
  }

  mqtt.loop();  // ต้องเรียกทุกรอบ ไม่อย่างนั้นจะไม่ได้รับคำสั่ง LED และหลุดการเชื่อมต่อ

  if (publishNow || millis() - lastPublish >= PUBLISH_MS) {
    publishNow = false;
    lastPublish = millis();
    publishShadow();
  }
}
