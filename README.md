# TaTul

หน้าเว็บ dashboard สำหรับ lab embedded แสดงอุณหภูมิ ความชื้น และค่าแสงจาก ESP32
ผ่าน NETPIE 2020 พร้อมปุ่มเปิด/ปิด LED บนบอร์ด

ใช้ HTML/CSS/JavaScript ล้วน ไม่ต้องติดตั้งอะไร และไม่ต้องใช้ framework หรือ library ภายนอก

## การไหลของข้อมูล

```
ESP32 --MQTT--> NETPIE Shadow <--REST-- หน้าเว็บ
```

- **อ่านค่า:** ESP32 publish ค่าเซนเซอร์ไปที่ `@shadow/data/update` ผ่าน MQTT
  หน้าเว็บดึงค่าล่าสุดจาก shadow ด้วย `GET /shadow/data?alias=esp32` ทุก 2 วินาที
- **สั่ง LED:** หน้าเว็บส่ง `PUT /message?topic=led` (body เป็น `on` หรือ `off`)
  NETPIE ส่งต่อให้ ESP32 ทาง MQTT topic `@msg/led`
  จากนั้นบอร์ดอัปเดตค่า `led` ใน shadow แล้วหน้าเว็บแสดงสถานะตามค่านั้น

## โครงสร้างไฟล์

```
web/
├── index.html          หน้าเว็บ
├── style.css           หน้าตา
├── app.js              ดึงข้อมูล วาดกราฟ และสั่ง LED
├── config.example.js   ตัวอย่างการตั้งค่า
└── config.js           ค่าจริงของคุณ (สร้างเอง ไม่อยู่ใน git)
```

## เปิดหน้าเว็บในโหมด mock

โหมด mock ใช้ข้อมูลจำลอง ไม่ต้องมีบอร์ดหรือบัญชี NETPIE เหมาะสำหรับลองหน้าเว็บก่อน

- **เปิดไฟล์ตรง ๆ:** ดับเบิลคลิก `web/index.html` ให้เปิดในเบราว์เซอร์
- **ใช้ Live Server (VS Code):** ติดตั้ง extension "Live Server"
  แล้วคลิกขวาที่ `web/index.html` เลือก **Open with Live Server**

หน้าเว็บจะเข้าโหมด mock เองถ้าเป็นกรณีใดกรณีหนึ่งต่อไปนี้

- ยังไม่มีไฟล์ `web/config.js` (console จะแจ้งว่าโหลด `config.js` ไม่ได้ ไม่ต้องกังวล)
- ตั้ง `mock: true` ใน `config.js`
- ยังไม่ได้ใส่ `clientId` / `token` หรือยังเป็นข้อความตัวอย่าง `YOUR_...`

ในโหมด mock จุดสถานะมุมขวาบนจะเป็นสีส้ม และกดปุ่ม LED ได้ตามปกติ

## ตั้งค่า NETPIE

1. เข้า [NETPIE Portal](https://portal.netpie.io) แล้วสร้าง **Project**
2. ใน Project สร้าง **Device Group** 1 กลุ่ม
3. ใน Device Group เดียวกันนั้น สร้าง device 2 ตัว
   - `esp32`: ใช้กับบอร์ด ตั้ง alias เป็น `esp32` ให้ตรงกับ `boardAlias`
   - `web`: ใช้กับหน้าเว็บ
4. คัดลอกไฟล์ตัวอย่างเป็น `config.js`

   ```sh
   cp web/config.example.js web/config.js
   ```

5. เปิด `web/config.js` แล้วใส่ **Client ID** และ **Token** ของ device `web`
   (ไม่ใช่ของ `esp32`) จากนั้นเปิดหน้าเว็บผ่าน Live Server

ค่าที่ตั้งได้ใน `config.js`

| ค่า | ค่าเริ่มต้น | ความหมาย |
| --- | --- | --- |
| `clientId` | - | Client ID ของ device `web` |
| `token` | - | Token ของ device `web` |
| `boardAlias` | `'esp32'` | alias ของ device บอร์ดที่จะอ่าน shadow |
| `ledTopic` | `'led'` | ชื่อ topic สำหรับสั่ง LED (บอร์ดรับที่ `@msg/<ledTopic>`) |
| `pollMs` | `2000` | ดึงข้อมูลทุกกี่มิลลิวินาที |
| `staleAfterSec` | `30` | shadow ไม่อัปเดตเกินกี่วินาที จึงขึ้นว่าบอร์ด offline |
| `mock` | `false` | `true` = ใช้ข้อมูลจำลอง |

> **ข้อควรระวัง:** repo นี้เป็น public และ `web/config.js` ถูก ignore ไว้ใน `.gitignore` แล้ว
> อย่าเอา token ไปใส่ในไฟล์อื่นที่ถูก commit

## สิ่งที่ฝั่งบอร์ดต้องทำ

### 1. ส่งค่าเซนเซอร์เข้า shadow

publish ไปที่ topic `@shadow/data/update` ด้วย payload แบบนี้

```json
{"data":{"temp":28.5,"hum":61.2,"light":2048,"led":false}}
```

| field | ชนิด | หน่วย / ช่วงค่า | ความหมาย |
| --- | --- | --- | --- |
| `temp` | number | °C | อุณหภูมิ |
| `hum` | number | % (0–100) | ความชื้นสัมพัทธ์ |
| `light` | number | ADC 12-bit (0–4095) | ค่าแสงที่อ่านได้จาก `analogRead()` |
| `led` | boolean | `true` / `false` | สถานะ LED จริงบนบอร์ด (`true` = ติด) |

ชื่อ field ต้องเป็นตัวพิมพ์เล็กตามตาราง และต้องอยู่ใต้ `"data"`
ควรส่งถี่กว่า `staleAfterSec` (ค่าเริ่มต้น 30 วินาที) เช่น ทุก 2–5 วินาที
ไม่อย่างนั้นหน้าเว็บจะขึ้นว่าบอร์ด offline

### 2. รับคำสั่ง LED

subscribe topic `@msg/led` ข้อความที่ได้รับเป็นข้อความธรรมดา `on` หรือ `off`

เมื่อได้รับคำสั่ง ให้เปิด/ปิด LED แล้ว publish `@shadow/data/update` อีกครั้งพร้อมค่า `led` ใหม่
หน้าเว็บจะแสดงสถานะ LED ตามค่าใน shadow ถ้าบอร์ดไม่อัปเดต `led` สถานะบนหน้าเว็บจะไม่เปลี่ยน

## แก้ปัญหา

**Console ขึ้น HTTP 401 / 403 และหน้าเว็บขึ้น "เชื่อมต่อ NETPIE ไม่ได้"**

- `clientId` หรือ `token` ผิด ให้คัดลอกใหม่จากหน้า device `web` ใน NETPIE Portal
  (ต้องเป็นของ `web` ไม่ใช่ของ `esp32`)
- device `web` กับ `esp32` อยู่คนละ Device Group: การอ่าน shadow ด้วย alias ทำได้เฉพาะ device ใน group เดียวกัน
- `boardAlias` ไม่ตรงกับ alias ของ device บอร์ด

**Console ขึ้น CORS error หรือ `Failed to fetch`**

เบราว์เซอร์บางตัวบล็อก request จากหน้าที่เปิดเป็นไฟล์ (`file://`)
ให้เปิดผ่าน Live Server แทน (URL จะเป็น `http://127.0.0.1:5500/...`)

**ค่าบนการ์ดขึ้นเป็น "-"**

ชื่อ field ใน shadow ไม่ตรงกับที่หน้าเว็บอ่าน ตรวจว่าบอร์ดส่ง `temp`, `hum`, `light`, `led`
(ตัวพิมพ์เล็ก) อยู่ใต้ `"data"` ดูค่าจริงได้ที่หน้า device `esp32` → Shadow ใน NETPIE Portal

**ขึ้นว่า "บอร์ดไม่ได้ส่งข้อมูลมาสักพัก"**

shadow ไม่ได้อัปเดตนานกว่า `staleAfterSec` วินาที ตรวจว่าบอร์ดต่อ WiFi และ MQTT ได้ และยัง publish อยู่
