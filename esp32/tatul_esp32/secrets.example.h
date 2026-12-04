// ตัวอย่างไฟล์ค่าลับของบอร์ด
//
// วิธีใช้: คัดลอกไฟล์นี้เป็น secrets.h (ไว้ในโฟลเดอร์ tatul_esp32 เดียวกัน) แล้วใส่ค่าจริง
// secrets.h ถูก ignore ใน .gitignore แล้ว ห้าม commit เพราะ repo นี้เป็น public
#pragma once

// WiFi ต้องเป็นคลื่น 2.4 GHz (ESP32 ต่อ 5 GHz ไม่ได้)
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// credential ของ device "esp32" ใน NETPIE Portal (ไม่ใช่ของ device "web")
#define NETPIE_CLIENT_ID "YOUR_ESP32_CLIENT_ID"
#define NETPIE_TOKEN "YOUR_ESP32_TOKEN"
#define NETPIE_SECRET "YOUR_ESP32_SECRET"
