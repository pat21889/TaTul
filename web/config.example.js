// ตัวอย่างการตั้งค่า NETPIE สำหรับหน้า TaTul Dashboard
//
// วิธีใช้: คัดลอกไฟล์นี้เป็น config.js (ไว้ในโฟลเดอร์ web/ เหมือนกัน) แล้วแก้ค่าด้านล่าง
//   cp web/config.example.js web/config.js
//
// สำคัญ:
// - clientId / token ต้องเป็นของ device "web" ไม่ใช่ของบอร์ด (device "esp32")
// - config.js ถูก ignore ไว้ใน .gitignore แล้ว ห้าม commit เพราะ repo นี้เป็น public
// - ถ้าไม่มี config.js หรือยังไม่ได้แก้ clientId/token หน้าเว็บจะใช้โหมด MOCK เอง
window.NETPIE_CONFIG = {
  clientId: 'YOUR_WEB_CLIENT_ID', // Client ID ของ device "web"
  token: 'YOUR_WEB_TOKEN',        // Token ของ device "web"
  boardAlias: 'esp32',            // alias ของ device บอร์ด (ต้องอยู่ Device Group เดียวกับ web)
  ledTopic: 'led',                // ส่งคำสั่ง LED ไปที่ topic @msg/led
  pollMs: 2000,                   // ดึงข้อมูลจาก shadow ทุกกี่มิลลิวินาที
  staleAfterSec: 30,              // shadow ไม่อัปเดตเกินกี่วินาที จึงถือว่าบอร์ด offline
  mock: false,                    // true = ใช้ข้อมูลจำลอง ไม่เชื่อมต่อ NETPIE
};
