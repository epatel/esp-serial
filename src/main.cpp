// ESP-03 (esp8266) WiFi <-> UART bridge for the Single Board Relay Computer.
//
// WiFi setup is done with WiFiManager:
//   - First boot (or the saved network can't be reached): the ESP opens the
//     access point SETUP_AP_SSID at 192.168.0.1. Join it and a captive portal
//     opens; pick your network and enter its password. Credentials are saved
//     in flash and the ESP switches to station mode.
//   - The bridge (TCP port 4200) works in both states, on the AP too.
//   - If the network is lost for RECONNECT_PORTAL_MS, the portal reopens.
//   - If a saved network exists, the portal is idle (nobody joined the AP, no
//     bridge client) for PORTAL_IDLE_REBOOT_MS, the ESP reboots and retries the
//     saved network. This recovers from e.g. a power cut where the router
//     boots slower than the ESP. If the saved network comes back while the
//     portal is open, the portal is closed right away.
// mDNS: <HOSTNAME>.local, advertising _sbrc._tcp on port 4200.
//
// NOTE: Serial is wired to the relay computer, so never print debug text on it
// (WiFiManager debug output is compiled out with -DWM_NODEBUG).

#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <WiFiManager.h>
#include <WiFiClient.h>

#ifndef HOSTNAME
#define HOSTNAME "sbrc"
#endif
#ifndef SETUP_AP_SSID
#define SETUP_AP_SSID "sbrc-setup"
#endif
#ifndef SETUP_AP_PASSWORD
#define SETUP_AP_PASSWORD ""  // "" = open AP, otherwise >= 8 chars
#endif

#define UART_BAUD 9600
#define packTimeout 10
#define bufferSize 4096
#define CONNECT_TIMEOUT_S 20
#define RECONNECT_PORTAL_MS 60000UL
#define PORTAL_IDLE_REBOOT_MS 180000UL

const int port = 4200;

WiFiManager wm;
WiFiServer server(port);
WiFiClient client;

uint8_t buf1[bufferSize];
uint16_t i1 = 0;
uint8_t buf2[bufferSize];
uint16_t i2 = 0;

unsigned long lastConnected = 0;
unsigned long portalLastBusy = 0;
bool wasConnected = false;

static const char *apPassword() {
  return strlen(SETUP_AP_PASSWORD) ? SETUP_AP_PASSWORD : nullptr;
}

void setup() {
  delay(500);

  Serial.begin(UART_BAUD);
  Serial.setTimeout(packTimeout);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  wm.setDebugOutput(false);
  wm.setHostname(HOSTNAME);
  wm.setConfigPortalBlocking(false);  // keep the bridge running during setup
  wm.setConfigPortalTimeout(0);       // portal stays open until configured
  wm.setConnectTimeout(CONNECT_TIMEOUT_S);
  wm.setAPStaticIPConfig(IPAddress(192, 168, 0, 1), IPAddress(192, 168, 0, 1),
                         IPAddress(255, 255, 255, 0));
  wm.setTitle("Relay SBC serial bridge");

  // Connects with saved credentials; otherwise starts the portal and returns.
  wasConnected = wm.autoConnect(SETUP_AP_SSID, apPassword());
  lastConnected = millis();
  portalLastBusy = millis();

  MDNS.begin(HOSTNAME);
  MDNS.addService("sbrc", "tcp", port);
  MDNS.addService("telnet", "tcp", port);

  server.begin();
  server.setNoDelay(true);
}

static void handleWifi() {
  wm.process();
  MDNS.update();

  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected) {
    lastConnected = millis();
  }
  if (connected != wasConnected) {
    wasConnected = connected;
    MDNS.notifyAPChange();  // re-announce on the new interface/address
  }
  if (wm.getConfigPortalActive()) {
    if (connected) {
      // Saved network is back (e.g. router finished booting): close the AP.
      wm.stopConfigPortal();
      WiFi.mode(WIFI_STA);
      MDNS.notifyAPChange();
    } else if (WiFi.softAPgetStationNum() > 0 || client.connected()) {
      portalLastBusy = millis();  // someone is configuring or using the bridge
    } else if (wm.getWiFiIsSaved() &&
               millis() - portalLastBusy > PORTAL_IDLE_REBOOT_MS) {
      ESP.restart();  // retry the saved network from a clean boot
    }
  }

  // Network gone for a while: reopen the setup portal (non-blocking).
  if (!connected && !wm.getConfigPortalActive() &&
      millis() - lastConnected > RECONNECT_PORTAL_MS) {
    wm.startConfigPortal(SETUP_AP_SSID, apPassword());
    lastConnected = millis();
    portalLastBusy = millis();
  }
}

void loop() {
  handleWifi();

  if (!client.connected()) {
    WiFiClient next = server.accept();
    if (next) {
      client = next;
      client.setNoDelay(true);
    }
    return;
  }

  if (client.available()) {
    int availableForWrite = Serial.availableForWrite();
    if (availableForWrite > bufferSize) {
      availableForWrite = bufferSize;
    }
    while (client.available() && i1 < availableForWrite) {
      buf1[i1++] = (uint8_t)client.read();
    }
    Serial.write(buf1, i1);
    i1 = 0;
  }

  if (Serial.available()) {
    i2 = Serial.readBytes(buf2, bufferSize);
    uint16_t offset = 0;
    while (i2 > offset && client.connected()) {
      if (offset != 0) {
        delay(packTimeout);
      }
      offset += client.write(&buf2[offset], i2 - offset);
    }
    i2 = 0;
  }
}
