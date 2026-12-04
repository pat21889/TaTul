# TaTul

lab embedded: ESP32 อ่านค่าเซนเซอร์แล้วส่งขึ้น NETPIE 2020 ดูค่าและสั่งเปิด/ปิด LED ผ่าน dashboard ของ NETPIE

| เซนเซอร์ | ค่าที่ส่งขึ้น shadow |
| --- | --- |
| Gyroscope module (MPU6050) | ความเร่ง X/Y/Z และความเร็วเชิงมุม X/Y/Z |
| Vibration switch module (KY-002) | ตรวจพบการสั่นหรือไม่ |
| Key switch module (KY-004) | ปุ่มถูกกดหรือไม่ |

## การไหลของข้อมูล

```
ESP32 --MQTT--> NETPIE Shadow --> NETPIE Dashboard
ESP32 <--MQTT-- @msg/led <------- ปุ่ม LED บน Dashboard
```

- **อ่านค่า:** ESP32 publish ค่าเซนเซอร์ไปที่ `@shadow/data/update` ผ่าน MQTT
  widget บน NETPIE Dashboard ผูกกับค่าใน shadow ของ device `esp32`
- **สั่ง LED:** ปุ่มบน dashboard ส่งข้อความ `on` / `off` ไปที่ topic `@msg/led`
  บอร์ดเปิด/ปิด LED แล้วอัปเดตค่า `led` ใน shadow

## โครงสร้างไฟล์

```
esp32/tatul_esp32/      ESP32 อ่านเซนเซอร์เอง แล้วส่งขึ้น NETPIE
├── tatul_esp32.ino     โค้ดบอร์ด (Arduino IDE)
├── secrets.example.h   ตัวอย่างค่า WiFi และ credential
└── secrets.h           ค่าจริงของคุณ (สร้างเอง ไม่อยู่ใน git)

esp32/uart_test/        ขั้นที่ 1: รับข้อความจาก STM32 ทาง UART แล้วพิมพ์ออก Serial Monitor
esp32/netpie_bridge/    ขั้นที่ 2: รับข้อความจาก STM32 ทาง UART แล้วส่งต่อขึ้น NETPIE shadow
├── netpie_bridge.ino
├── secrets.example.h
└── secrets.h           (สร้างเอง ไม่อยู่ใน git)
```

## ตั้งค่า NETPIE

1. เข้า [NETPIE Portal](https://portal.netpie.io) แล้วสร้าง **Project** และ **Device Group**
2. ใน Device Group สร้าง device ชื่อ `esp32` สำหรับบอร์ด
3. สร้าง **Dashboard** ใน Project เพิ่ม datasource เป็น device `esp32`
   แล้วเพิ่ม widget ที่อ่านค่าจาก shadow (`ax`, `ay`, `az`, `gx`, `gy`, `gz`, `vib`, `btn`, `led`)
   และปุ่มที่ publish `on` / `off` ไปที่ `@msg/led`

ทดสอบโดยยังไม่ต้องมีบอร์ด: ส่งค่าเข้า shadow ด้วย `curl` (ใช้ credential ของ device **esp32**)
แล้วดูว่าค่าขึ้นบน dashboard

```sh
curl -X PUT "https://api.netpie.io/v2/device/shadow/data" \
  -H "Authorization: Device <ESP32_CLIENT_ID>:<ESP32_TOKEN>" \
  -H "Content-Type: application/json" \
  -d '{"data":{"ax":0.1,"ay":0.0,"az":9.8,"gx":0,"gy":0,"gz":0,"vib":true,"btn":false,"led":false}}'
```

## สิ่งที่ฝั่งบอร์ดต้องทำ

### 0. เชื่อมต่อ MQTT

ใช้ credential ของ device **esp32**

| ค่า | ใส่อะไร |
| --- | --- |
| Host | `mqtt.netpie.io` |
| Port | `1883` (หรือ `1884` ถ้าใช้ TLS) |
| Client ID | Client ID ของ device `esp32` |
| Username | Token ของ device `esp32` |
| Password | Secret ของ device `esp32` (ไม่บังคับ) |

### 1. ส่งค่าเซนเซอร์เข้า shadow

publish ไปที่ topic `@shadow/data/update` ด้วย payload แบบนี้

```json
{"data":{"ax":0.12,"ay":-0.05,"az":9.79,"gx":0.4,"gy":-1.2,"gz":0.1,"vib":false,"btn":false,"led":false}}
```

| field | ชนิด | หน่วย | มาจาก | ความหมาย |
| --- | --- | --- | --- | --- |
| `ax`, `ay`, `az` | number | m/s² | MPU6050 | ความเร่งแกน X / Y / Z (วางนิ่ง ๆ แกนที่ชี้ขึ้นจะได้ประมาณ 9.8) |
| `gx`, `gy`, `gz` | number | °/s | MPU6050 | ความเร็วเชิงมุมรอบแกน X / Y / Z |
| `vib` | boolean | - | KY-002 | `true` = ตรวจพบการสั่นตั้งแต่ publish รอบก่อน |
| `btn` | boolean | - | KY-004 | `true` = ปุ่มถูกกด (หรือกดค้างอยู่) ตั้งแต่ publish รอบก่อน |
| `led` | boolean | - | LED | สถานะ LED จริงบนบอร์ด (`true` = ติด) |

- ชื่อ field ต้องเป็นตัวพิมพ์เล็กตามตาราง และต้องอยู่ใต้ `"data"`
- ถ้าใช้ไลบรารี Adafruit_MPU6050: ค่าความเร่งได้เป็น m/s² อยู่แล้ว
  แต่ค่า gyro ได้เป็น rad/s ให้คูณ 57.2958 เป็น °/s ก่อนส่ง
- **`vib` และ `btn` ต้อง "จำไว้" (latch):** KY-002 กับ KY-004 ให้สัญญาณสั้นมาก
  ถ้าอ่านขาเฉพาะตอนจะ publish จะพลาดเกือบทุกครั้ง ให้บอร์ดคอยอ่านขาตลอดเวลา (หรือใช้ interrupt)
  พอเจอการสั่น/การกดให้ตั้งตัวแปรเป็น `true` ค้างไว้ แล้วรีเซ็ตเป็น `false` หลัง publish เสร็จ
  ไม่ต้อง publish ทุกครั้งที่สั่น เพราะ KY-002 สั่นทีหนึ่งให้สัญญาณหลายสิบครั้ง จะส่งข้อความถี่เกินไป
- ควร publish เป็นรอบสม่ำเสมอ เช่น ทุก 2 วินาที

### 2. รับคำสั่ง LED

subscribe topic `@msg/led` ข้อความที่ได้รับเป็นข้อความธรรมดา `on` หรือ `off`

เมื่อได้รับคำสั่ง ให้เปิด/ปิด LED แล้ว publish `@shadow/data/update` อีกครั้งพร้อมค่า `led` ใหม่
dashboard จะแสดงสถานะ LED ตามค่าใน shadow ถ้าบอร์ดไม่อัปเดต `led` สถานะบน dashboard จะไม่เปลี่ยน

## อัปโหลดโค้ดบอร์ด (Arduino IDE)

`esp32/tatul_esp32/tatul_esp32.ino` ทำทุกข้อในหัวข้อ "สิ่งที่ฝั่งบอร์ดต้องทำ" ไว้แล้ว

1. **Boards Manager:** ติดตั้ง **esp32 by Espressif Systems**
2. **Library Manager:** ติดตั้ง **PubSubClient** (Nick O'Leary) และ **Adafruit MPU6050**
   (ถ้าถามให้ติดตั้งไลบรารีที่ต้องใช้ร่วมกันด้วย ให้กด Install All)
3. คัดลอก `secrets.example.h` เป็น `secrets.h` ในโฟลเดอร์เดียวกัน
   แล้วใส่ชื่อ/รหัส WiFi (ต้องเป็น 2.4 GHz) และ Client ID / Token / Secret ของ device **esp32**
4. เปิด `tatul_esp32.ino` เลือกบอร์ด **ESP32S3 Dev Module** (หรือ **ESP32 Dev Module** ถ้าเป็นรุ่นแรก) และเลือก Port
5. กด Upload แล้วเปิด Serial Monitor ที่ **115200** baud
   ควรเห็น `WiFi: connected`, `NETPIE: connected` และ JSON ที่ส่งทุก 2 วินาที

ESP32-S3: ถ้าเสียบสายที่พอร์ต USB ของชิปเอง (ไม่ใช่พอร์ต UART) แล้ว Serial Monitor ไม่ขึ้นอะไร
ให้ตั้ง **Tools → USB CDC On Boot → Enabled** แล้วอัปโหลดใหม่

การต่อสาย (ขาเปลี่ยนได้ที่ต้นไฟล์ `.ino`) ใช้ไฟ 3.3V ทั้งหมด เพราะขา GPIO ของ ESP32 รับได้แค่ 3.3V

| อุปกรณ์ | ESP32-S3 | ESP32 รุ่นแรก |
| --- | --- | --- |
| MPU6050 SDA / SCL | GPIO 8 / GPIO 9 | GPIO 21 / GPIO 22 |
| KY-002 ขา S | GPIO 4 | GPIO 27 |
| KY-004 ขา S | GPIO 5 | GPIO 26 |
| LED | ไฟ RGB ในตัวบอร์ด | LED ในตัวบอร์ด (GPIO 2) |

ถ้า LED ในตัวบอร์ดไม่ติด ให้ต่อ LED ภายนอกอนุกรมกับตัวต้านทาน 220Ω แล้วแก้ `LED_PIN` ในโค้ด

## STM32 → ESP32 → NETPIE (`uart_test` และ `netpie_bridge`)

ใช้กับโค้ด STM32 ในโฟลเดอร์ `project/` ซึ่งส่งข้อความเป็นบรรทัดทาง UART ให้ ESP32-S3
แล้ว ESP32 ทำหน้าที่เป็นสะพานส่งต่อขึ้น NETPIE

### การต่อสาย (ใช้ร่วมกันทั้งสอง sketch, ไฟ 3.3V และต่อ GND ร่วมกัน)

| ESP32-S3 | STM32 |
| --- | --- |
| GPIO 18 (RX) | PA11 (USART6 TX) |
| GPIO 17 (TX) | PA12 (USART6 RX) |
| GND | GND |

UART ตั้งไว้ที่ 115200 baud, 8N1 ถ้า GPIO 17/18 ไม่ว่าง ให้แก้ `STM_RX_PIN` / `STM_TX_PIN` ต้นไฟล์

### ข้อความที่ STM32 ส่งมา (1 บรรทัดต่อ 1 ข้อความ จบด้วย `\n`)

| ข้อความ | ความหมาย |
| --- | --- |
| `EVT,BOOT` | STM32 เพิ่งเริ่มทำงาน |
| `EVT,SUSPECT` | สงสัยว่าล้ม กำลังนับถอยหลัง |
| `EVT,FALL` | นับถอยหลังหมดโดยไม่มีใครกด OK ถือว่าล้มจริง |
| `EVT,OK` | กดปุ่ม OK กลับสู่สถานะปกติ |
| `EVT,CHECKIN` | กดปุ่ม OK ตอนสถานะปกติ (ผู้สูงอายุ check-in) |
| `HB,<STATE>,<seconds>` | heartbeat ทุก 5 วินาที บอกสถานะปัจจุบันและ uptime ของ STM32 |

### ขั้นที่ 1: `uart_test`

ยังไม่ต่อ WiFi ใช้ทดสอบสายและ protocol อย่างเดียว อัปโหลดแล้วเปิด Serial Monitor ที่ 115200 baud
จะเห็นทุกบรรทัดที่ STM32 ส่งมาขึ้นต้นด้วย `STM32: ...`

ทดสอบโดยไม่มี STM32: ต่อสาย GPIO 17 เข้า GPIO 18 ตั้ง line ending ของ Serial Monitor เป็น **Newline**
แล้วพิมพ์ข้อความใด ๆ ข้อความจะวนกลับมาเป็น `STM32: ...`

### ขั้นที่ 2: `netpie_bridge`

1. **Library Manager:** ติดตั้ง **PubSubClient** (Nick O'Leary)
2. คัดลอก `esp32/netpie_bridge/secrets.example.h` เป็น `secrets.h` แล้วใส่ WiFi (2.4 GHz)
   และ Client ID / Token / Secret ของ device ใน NETPIE
3. อัปโหลด แล้วเปิด Serial Monitor ที่ 115200 baud ควรเห็น `NETPIE: connected`
   และ `-> NETPIE: {...}` ทุกครั้งที่ส่งค่า

บอร์ด publish ไปที่ `@shadow/data/update` ทันทีเมื่อได้รับ `EVT,...` และทุกครั้งที่ได้รับ heartbeat (ประมาณทุก 5 วินาที)

```json
{"data":{"state":"NORMAL","last_event":"BOOT","uptime_s":120,"fall_count":0,"wifi_rssi":-58}}
```

| field | ชนิด | ความหมาย |
| --- | --- | --- |
| `state` | string | `NORMAL` / `SUSPECT` / `ALERT` (ได้ `ALERT` เมื่อได้รับ `EVT,FALL`) |
| `last_event` | string | ชื่อ event ล่าสุด เช่น `FALL`, `OK`, `CHECKIN` |
| `uptime_s` | number | uptime ของ STM32 (วินาที) จาก heartbeat |
| `fall_count` | number | จำนวนครั้งที่ล้มนับตั้งแต่ ESP32 เปิดเครื่อง (รีเซ็ตเมื่อ ESP32 รีบูต) |
| `wifi_rssi` | number | ความแรงสัญญาณ WiFi ของ ESP32 (dBm) |

ผูก widget บน NETPIE Dashboard กับ field เหล่านี้ได้เลย
`netpie_bridge` ไม่ได้ subscribe `@msg/led` ปุ่ม LED บน dashboard จึงใช้กับ sketch นี้ไม่ได้

ทดสอบโดยไม่มี STM32: ตั้ง line ending ของ Serial Monitor เป็น **Newline** แล้วพิมพ์ เช่น `EVT,FALL`
บอร์ดจะทำเหมือนได้รับบรรทัดนั้นจาก STM32 และส่งค่าขึ้น NETPIE
