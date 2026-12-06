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

#define BAUD 115200

void setup() {
  Serial.begin(BAUD);   // USB CDC (rate is ignored)
  Serial1.begin(BAUD);  // pins 0/1 to the ESP
}

void loop() {
  while (Serial.available())  Serial1.write(Serial.read());
  while (Serial1.available()) Serial.write(Serial1.read());
}
