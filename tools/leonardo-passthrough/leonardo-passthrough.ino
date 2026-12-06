// Arduino Leonardo (ATmega32U4) as a USB-serial adapter for flashing the ESP-03.
//
// The Leonardo has native USB and no separate USB-serial chip, so pins 0/1
// (Serial1) are not connected to USB. This sketch copies bytes between USB
// (Serial) and Serial1. Open it in the Arduino IDE, board "Arduino Leonardo".
//
// Wiring (data lines crossed):
//   Leonardo 5V        -> ESP board regulator input
//   Leonardo GND       -> ESP board GND
//   Leonardo pin 1 TX  -> ESP RX
//   Leonardo pin 0 RX  -> ESP TX
//
// BAUD must match upload_speed in platformio.ini. Lower both to 57600 if
// uploads fail part-way.
//
// Data is moved in blocks: writing to USB one byte at a time sends one USB
// packet per byte, which is slower than the UART and makes the sketch fall
// behind and stall on bursts.

#define BAUD 115200

static uint8_t buf[64];

// Workaround for an Arduino AVR core bug: when the host sends a zero-length
// USB packet (macOS does after transfers that are a multiple of 64 bytes),
// USB_Recv() never releases the empty OUT bank, so the host's writes are
// NAKed forever and the passthrough hangs. Release such a bank here.
#define CDC_RX_EP 2  // CDC_ENDPOINT_OUT in the core's USBDesc.h
static void releaseEmptyRxBank() {
  uint8_t sreg = SREG;
  cli();
  UENUM = CDC_RX_EP;
  if ((UEINTX & (1 << RXOUTI)) && UEBCLX == 0) {
    UEINTX = 0x6B;  // same as the core's ReleaseRX(): clear FIFOCON and RXOUTI
  }
  SREG = sreg;
}

void setup() {
  Serial.begin(BAUD);   // USB CDC (rate is ignored)
  Serial1.begin(BAUD);  // pins 0/1 to the ESP
}

void loop() {
  releaseEmptyRxBank();

  // USB -> ESP, only as much as the UART TX buffer can take without blocking
  int n = Serial.available();
  if (n > 0) {
    int room = Serial1.availableForWrite();
    if (n > room) n = room;
    if (n > (int)sizeof(buf)) n = sizeof(buf);
    if (n > 0) {
      n = Serial.readBytes(buf, n);
      Serial1.write(buf, n);
    }
  }

  // ESP -> USB, as one USB packet
  n = Serial1.available();
  if (n > 0) {
    if (n > (int)sizeof(buf)) n = sizeof(buf);
    for (int i = 0; i < n; i++) buf[i] = Serial1.read();
    Serial.write(buf, n);
  }
}
