// ESP32-S3 step 1: receive the text lines from the STM32 and print them on the USB serial monitor.
// No WiFi yet. This only proves the wiring and the protocol.
//
// Wiring (3.3 V logic, common GND):
//   ESP32 GPIO18 (RX)  <-  STM32 PA11 (USART6 TX)
//   ESP32 GPIO17 (TX)  ->  STM32 PA12 (USART6 RX)
//   ESP32 GND          --  STM32 GND
//
// If you use a different board and GPIO17/18 are not free, change the two numbers below.

#define STM_RX_PIN 18
#define STM_TX_PIN 17

String line;

void handleLine(const String &l) {
  if (l.length() == 0) return;
  Serial.print("STM32: ");
  Serial.println(l);

  // Protocol from the STM32:  EVT,<BOOT|SUSPECT|FALL|OK|CHECKIN>   HB,<STATE>,<seconds>
  if (l.startsWith("EVT,FALL"))         Serial.println("  >>> FALL ALERT");
  else if (l.startsWith("EVT,SUSPECT")) Serial.println("  ... suspected fall, countdown running");
  else if (l.startsWith("EVT,OK"))      Serial.println("  OK pressed, back to normal");
  else if (l.startsWith("EVT,CHECKIN")) Serial.println("  elder checked in");
  else if (l.startsWith("HB,"))         Serial.println("  (heartbeat)");
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200, SERIAL_8N1, STM_RX_PIN, STM_TX_PIN);
  delay(500);
  Serial.println("ESP32-S3 ready, waiting for lines from the STM32...");
}

void loop() {
  // Self-test: anything you type in the Serial Monitor is sent out on the STM32 UART.
  // With GPIO17 jumpered to GPIO18 (STM32 not connected) it comes straight back as "STM32: ...".
  // Set the Serial Monitor line ending to "Newline".
  while (Serial.available()) Serial1.write(Serial.read());

  while (Serial1.available()) {
    char c = (char)Serial1.read();
    if (c == '\r') continue;
    if (c == '\n') { handleLine(line); line = ""; }
    else if (line.length() < 120) line += c;
  }
}
