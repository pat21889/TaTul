# TaTul

หน้าเว็บ dashboard สำหรับ lab embedded แสดงค่าจากเซนเซอร์บน ESP32 ผ่าน NETPIE 2020
พร้อมปุ่มเปิด/ปิด LED บนบอร์ด

| เซนเซอร์ | สิ่งที่แสดงบนหน้าเว็บ |
| --- | --- |
| Gyroscope module (MPU6050) | ความเร่ง X/Y/Z (พร้อมกราฟ 60 จุดล่าสุด) และความเร็วเชิงมุม X/Y/Z |
| Vibration switch module (KY-002) | ตรวจพบการสั่นหรือไม่ และเวลาที่สั่นล่าสุด |
| Key switch module (KY-004) | ปุ่มถูกกดหรือไม่ และเวลาที่กดล่าสุด |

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

esp32/tatul_esp32/
├── tatul_esp32.ino     โค้ดบอร์ด (Arduino IDE)
├── secrets.example.h   ตัวอย่างค่า WiFi และ credential
└── secrets.h           ค่าจริงของคุณ (สร้างเอง ไม่อยู่ใน git)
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
   - ชื่อ `esp32`: ใช้กับบอร์ด (ชื่อ device นี้คือค่าที่ใส่ใน `boardAlias` ต้องตรงกันทุกตัวอักษร)
   - ชื่อ `web`: ใช้กับหน้าเว็บ
4. คัดลอกไฟล์ตัวอย่างเป็น `config.js`

   ```sh
   cp web/config.example.js web/config.js
   ```

5. เปิด `web/config.js` แล้วใส่ **Client ID** และ **Token** ของ device `web`
   (ไม่ใช่ของ `esp32`) จากนั้นเปิดหน้าเว็บผ่าน Live Server

### ทดสอบโดยยังไม่ต้องมีบอร์ด

ใช้ `curl` ส่งค่าเข้า shadow แทนบอร์ด (ใช้ credential ของ device **esp32**)

```sh
curl -X PUT "https://api.netpie.io/v2/device/shadow/data" \
  -H "Authorization: Device <ESP32_CLIENT_ID>:<ESP32_TOKEN>" \
  -H "Content-Type: application/json" \
  -d '{"data":{"ax":0.1,"ay":0.0,"az":9.8,"gx":0,"gy":0,"gz":0,"vib":true,"btn":false,"led":false}}'
```

แล้วลองอ่านกลับแบบเดียวกับที่หน้าเว็บทำ (ใช้ credential ของ device **web**)

```sh
curl "https://api.netpie.io/v2/device/shadow/data?alias=esp32" \
  -H "Authorization: Device <WEB_CLIENT_ID>:<WEB_TOKEN>"
```

ถ้าคำสั่งที่สองได้ค่า `data` ที่เพิ่งส่งกลับมา แปลว่า credential และ Device Group ถูกต้อง
เปิดหน้าเว็บภายใน 30 วินาทีหลังส่ง จะเห็นจุดสถานะสีเขียวและค่าที่ส่งไป

ค่าที่ตั้งได้ใน `config.js`

| ค่า | ค่าเริ่มต้น | ความหมาย |
| --- | --- | --- |
| `clientId` | - | Client ID ของ device `web` |
| `token` | - | Token ของ device `web` |
| `boardAlias` | `'esp32'` | ชื่อ device ของบอร์ดที่จะอ่าน shadow |
| `ledTopic` | `'led'` | ชื่อ topic สำหรับสั่ง LED (บอร์ดรับที่ `@msg/<ledTopic>`) |
| `pollMs` | `2000` | ดึงข้อมูลทุกกี่มิลลิวินาที |
| `staleAfterSec` | `30` | shadow ไม่อัปเดตเกินกี่วินาที จึงขึ้นว่าบอร์ด offline |
| `mock` | `false` | `true` = ใช้ข้อมูลจำลอง |

> **ข้อควรระวัง:** repo นี้เป็น public และ `web/config.js` ถูก ignore ไว้ใน `.gitignore` แล้ว
> อย่าเอา token ไปใส่ในไฟล์อื่นที่ถูก commit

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
- ควร publish เป็นรอบสม่ำเสมอ เช่น ทุก 2 วินาที (ให้ถี่กว่า `staleAfterSec` ซึ่งค่าเริ่มต้นคือ 30 วินาที)
  ไม่อย่างนั้นหน้าเว็บจะขึ้นว่าบอร์ด offline

### 2. รับคำสั่ง LED

subscribe topic `@msg/led` ข้อความที่ได้รับเป็นข้อความธรรมดา `on` หรือ `off`

เมื่อได้รับคำสั่ง ให้เปิด/ปิด LED แล้ว publish `@shadow/data/update` อีกครั้งพร้อมค่า `led` ใหม่
หน้าเว็บจะแสดงสถานะ LED ตามค่าใน shadow ถ้าบอร์ดไม่อัปเดต `led` สถานะบนหน้าเว็บจะไม่เปลี่ยน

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

## Deploy ขึ้น GitHub Pages (ให้ทุกคนเปิดได้)

workflow [`.github/workflows/deploy-pages.yml`](.github/workflows/deploy-pages.yml) จะ deploy โฟลเดอร์ `web/`
ทุกครั้งที่มีการ push ไฟล์ใน `web/` เข้า `main` (หรือกด **Run workflow** เองในแท็บ Actions)
และสร้าง `config.js` จาก repo secrets ให้ตอน deploy โดยไม่ต้อง commit token

ตั้งค่าครั้งแรก (ต้องเป็น admin ของ repo)

1. **Settings → Secrets and variables → Actions → New repository secret** เพิ่ม 2 ตัว
   - `NETPIE_CLIENT_ID` = Client ID ของ device "web"
   - `NETPIE_TOKEN` = Token ของ device "web"
2. **Settings → Pages → Build and deployment → Source** เลือก **GitHub Actions**
3. push เข้า `main` หรือกด Run workflow แล้วรอให้ job เสร็จ

หน้าเว็บจะอยู่ที่ `https://pat21889.github.io/TaTul/` ถ้ายังไม่ได้ตั้ง secrets หน้าเว็บจะขึ้นโหมด MOCK

> **คำเตือน:** token ถูกฝังใน `config.js` ที่เบราว์เซอร์โหลด ใครเปิด DevTools ก็เห็นได้
> และใช้อ่าน shadow / สั่ง LED ได้ ให้ใช้ token ของ device "web" เท่านั้น (ห้ามใช้ของบอร์ด)
> ถ้าสงสัยว่าโดนใช้ผิด ให้สร้าง token ใหม่ใน NETPIE Portal แล้วอัปเดต secret และ Run workflow ใหม่

## แก้ปัญหา

**Console ขึ้น HTTP 401 / 403 และหน้าเว็บขึ้น "เชื่อมต่อ NETPIE ไม่ได้"**

- `clientId` หรือ `token` ผิด ให้คัดลอกใหม่จากหน้า device `web` ใน NETPIE Portal
  (ต้องเป็นของ `web` ไม่ใช่ของ `esp32`)
- device `web` กับ `esp32` อยู่คนละ Device Group: การอ่าน shadow ของ device อื่นทำได้เฉพาะ device ใน group เดียวกัน
- `boardAlias` ไม่ตรงกับชื่อ device ของบอร์ด

**Console ขึ้น CORS error หรือ `Failed to fetch`**

เบราว์เซอร์บางตัวบล็อก request จากหน้าที่เปิดเป็นไฟล์ (`file://`)
ให้เปิดผ่าน Live Server แทน (URL จะเป็น `http://127.0.0.1:5500/...`)

**ค่าบนการ์ดขึ้นเป็น "-"**

ชื่อ field ใน shadow ไม่ตรงกับที่หน้าเว็บอ่าน ตรวจว่าบอร์ดส่ง `ax`, `ay`, `az`, `gx`, `gy`, `gz`,
`vib`, `btn`, `led` (ตัวพิมพ์เล็ก) อยู่ใต้ `"data"` ดูค่าจริงได้ที่หน้า device `esp32` → Shadow ใน NETPIE Portal
กราฟจะเพิ่มจุดเฉพาะเมื่อได้ครบทั้ง `ax`, `ay`, `az`

**การสั่น/ปุ่มบนหน้าเว็บไม่เปลี่ยนเลยทั้งที่สั่นหรือกดแล้ว**

บอร์ดน่าจะอ่านขาเฉพาะตอน publish ให้ทำแบบ latch ตามหัวข้อ "ส่งค่าเซนเซอร์เข้า shadow" ด้านบน

**ขึ้นว่า "บอร์ดไม่ได้ส่งข้อมูลมาสักพัก"**

shadow ไม่ได้อัปเดตนานกว่า `staleAfterSec` วินาที ตรวจว่าบอร์ดต่อ WiFi และ MQTT ได้ และยัง publish อยู่
