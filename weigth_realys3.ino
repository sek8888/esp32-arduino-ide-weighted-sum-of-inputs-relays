#include <WiFi.h>
#include "webContent.h"  // HTML content
#include <WebServer.h>
#include <DNSServer.h>
#include <EEPROM.h>

#define EEPROM_SIZE 64
#define INPUT_COUNT 12
#define OUTPUT_COUNT 4
#define BUTTON_PIN 39

const uint8_t inputPins[INPUT_COUNT] = {
  21, 23, 22, 4, 16, 17, 5,
  34, 35, 27, 26, 25  // second board
};

const uint8_t outputPins[OUTPUT_COUNT] = {
  18, 19,
  32, 33  // second board
};


// ==================== STRUCTURE ====================

struct __attribute__((packed)) OutputConfig {
  uint16_t inputMask;
  uint8_t switchOnLogic;
  uint8_t switchOnWeight;
  uint8_t switchOffLogic;
  uint8_t switchOffWeight;
};

struct __attribute__((packed)) DeviceConfig {
  uint8_t reactionTime;
  OutputConfig outputs[OUTPUT_COUNT];
  uint8_t checksum;
};

DeviceConfig config;

// ==================== WIFI + SERVER ====================

WebServer server(80);
bool captiveActive = false;
DNSServer dnsServer;

unsigned long lastInputCheck = 0;
bool inputState[INPUT_COUNT] = { 0 };


// ==================== HELPERS ====================

uint8_t parseLogic(const String &logic) {
  if (logic == ">") return 0;
  if (logic == ">=") return 1;
  if (logic == "<") return 2;
  if (logic == "<=") return 3;
  if (logic == "==") return 4;
  if (logic == "!=") return 5;
  return 0;
}

String logicToString(uint8_t code) {
  const char *list[] = { ">", ">=", "<", "<=", "==", "!=" };
  if (code < 6) return list[code];
  return ">";
}

uint8_t computeChecksum(const DeviceConfig &cfg) {
  const uint8_t *p = (const uint8_t *)&cfg;
  uint8_t sum = 0;
  for (size_t i = 0; i < sizeof(DeviceConfig) - 1; i++) sum += p[i];
  return sum;
}

bool evaluateLogic(int value, const String &logic, int weight) {
  if (logic == "==") return value == weight;
  if (logic == "!=") return value != weight;

  if (logic == ">=") return value >= weight;
  if (logic == ">") return value > weight;

  if (logic == "<=") return value <= weight;
  if (logic == "<") return value < weight;

  return false;
}

// ==================== EEPROM ====================

void saveConfig() {
  config.checksum = computeChecksum(config);
  EEPROM.put(0, config);
  EEPROM.commit();
}

bool loadConfig() {
  EEPROM.get(0, config);
  uint8_t calc = computeChecksum(config);
  Serial.printf("Stored checksum=%u, Calculated=%u\n", config.checksum, calc);
  return (config.checksum == calc);
}

void loadDefaults() {
  config.reactionTime = 5;
  for (int o = 0; o < OUTPUT_COUNT; o++) {
    config.outputs[o].inputMask = 0;
    config.outputs[o].switchOnLogic = 0;
    config.outputs[o].switchOnWeight = 1;
    config.outputs[o].switchOffLogic = 3;
    config.outputs[o].switchOffWeight = 0;
  }
  saveConfig();
}

// ==================== HANDLERS ====================

void handleRoot() {
  if (server.hostHeader() != WiFi.softAPIP().toString() && server.hostHeader() != "") {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString(), true);
    server.send(302, "text/plain", "");
    return;
  }

  server.send_P(200, "text/html", webContent);
}

void handleLoad() {
  String json = "{";
  json += "\"reactionTime\":" + String(config.reactionTime) + ",";
  json += "\"outputs\":[";
  for (int o = 0; o < OUTPUT_COUNT; o++) {
    json += "{";
    json += "\"inputMask\":" + String(config.outputs[o].inputMask) + ",";
    json += "\"switchOnLogic\":\"" + logicToString(config.outputs[o].switchOnLogic) + "\",";
    json += "\"switchOnWeight\":" + String(config.outputs[o].switchOnWeight) + ",";
    json += "\"switchOffLogic\":\"" + logicToString(config.outputs[o].switchOffLogic) + "\",";
    json += "\"switchOffWeight\":" + String(config.outputs[o].switchOffWeight);
    json += "}";
    if (o < OUTPUT_COUNT - 1) json += ",";
  }
  json += "]}";
  server.send(200, "application/json", json);
}

void handleSave() {
  if (server.hasArg("reactionTime"))
    config.reactionTime = server.arg("reactionTime").toInt();

  for (int o = 0; o < OUTPUT_COUNT; o++) {
    uint16_t mask = 0;
    for (int i = 0; i < INPUT_COUNT; i++) {
      String key = "input" + String(i) + "_out" + String(o);
      if (server.hasArg(key)) mask |= (1 << i);
    }
    config.outputs[o].inputMask = mask;
    config.outputs[o].switchOnLogic = parseLogic(server.arg("switchOnLogic" + String(o)));
    config.outputs[o].switchOnWeight = server.arg("switchOnWeight" + String(o)).toInt();
    config.outputs[o].switchOffLogic = parseLogic(server.arg("switchOffLogic" + String(o)));
    config.outputs[o].switchOffWeight = server.arg("switchOffWeight" + String(o)).toInt();
  }

  saveConfig();
  server.send(200, "text/plain", "Saved OK");
}

void handleReboot() {
  server.send(200, "text/plain", "Rebooting...");
  delay(1000);
  ESP.restart();
}

void handleNotFound() {
  // Captive portal detection
  if (server.hostHeader() != WiFi.softAPIP().toString()) {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString(), true);
    server.send(302, "text/plain", "");
    return;
  }

  server.send(404, "text/plain", "Not found");
}

// ==================== SETUPS ====================
void setupWebServer() {
  server.on("/", handleRoot);
  server.on("/save", handleSave);
  server.on("/load", handleLoad);
  server.on("/reboot", handleReboot);
  server.onNotFound(handleNotFound);
  server.begin();

  Serial.println("HTTP server started");
}

void setupWifiApDns() {
  // Configure softAP
  WiFi.mode(WIFI_AP);
  WiFi.softAP("DeviceConfig", "12345678");
  delay(500);

  // Start DNS server (catchall) -> redirect to AP IP
  dnsServer.start(53, "*", WiFi.softAPIP());
  delay(500);
}

// ==================== OPERATION MODE ====================

void handleOperationMode() {
  // Serial.println("OPERATION MODE");

  unsigned long now = millis();

  // Check inputs every reactionTime seconds
  if (now - lastInputCheck >= (config.reactionTime * 1000UL)) {
    lastInputCheck = now;

    static bool lastRead[INPUT_COUNT] = { 0 };
    static unsigned long stableStart[INPUT_COUNT] = { 0 };
    bool stableState[INPUT_COUNT] = { 0 };

    // Read all inputs and apply reactionTime stability filter
    for (int i = 0; i < INPUT_COUNT; i++) {
      bool current = (digitalRead(inputPins[i]) == LOW);  // active low

      if (current == lastRead[i]) {
        // same reading — check if stable long enough
        if (millis() - stableStart[i] >= (config.reactionTime * 1000UL)) {
          stableState[i] = current;
        } else {
          stableState[i] = inputState[i];  // keep previous stable value
        }
      } else {
        // state changed — restart timer
        lastRead[i] = current;
        stableStart[i] = millis();
        stableState[i] = inputState[i];  // keep previous until stable
      }
    }

    // Update global stable input states
    for (int i = 0; i < INPUT_COUNT; i++) {
      inputState[i] = stableState[i];

      Serial.print(i + 1);
      Serial.print("=");
      Serial.print(stableState[i]);
      Serial.print(", ");
    }
    Serial.println();



    // ==================== OUTPUT EVALUATION ====================
    for (int o = 0; o < OUTPUT_COUNT; o++) {
      int activeInputs = 0;

      // Count active inputs linked to this output via mask
      for (int i = 0; i < INPUT_COUNT; i++) {
        if (config.outputs[o].inputMask & (1 << i)) {
          if (inputState[i]) activeInputs++;
        }
      }
      Serial.print("Output[");
      Serial.print(o + 1);
      Serial.print("]: ");

      Serial.print("ON ->  value: ");
      Serial.print(activeInputs);
      Serial.print(" [ ");
      Serial.print(logicToString(config.outputs[o].switchOnLogic));
      Serial.print(" ");
      Serial.print(config.outputs[o].switchOnWeight);
      Serial.print(" ]");


      Serial.print(", OFF -> value: ");
      Serial.print(activeInputs);
      Serial.print(" [ ");
      Serial.print(logicToString(config.outputs[o].switchOffLogic));
      Serial.print(" ");
      Serial.print(config.outputs[o].switchOffWeight);
      Serial.print(" ]");


      Serial.println();

      // Decide output ON/OFF based on config
      bool turnOn = evaluateLogic(
        activeInputs,
        logicToString(config.outputs[o].switchOnLogic),
        config.outputs[o].switchOnWeight
      );

      bool turnOff = evaluateLogic(
        activeInputs,
        logicToString(config.outputs[o].switchOffLogic),
        config.outputs[o].switchOffWeight
      );

      if (turnOn) {
        digitalWrite(outputPins[o], LOW);  // relay ON (active low)
      } else if (turnOff) {
        digitalWrite(outputPins[o], HIGH);  // relay OFF
      }
    }
  }
}

// ==================== SETUP ====================

void setup() {
  Serial.begin(115200);
  // setup inputs and outputs
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  for (int i = 0; i < INPUT_COUNT; i++) pinMode(inputPins[i], INPUT_PULLUP);
  for (int i = 0; i < OUTPUT_COUNT; i++) {
    pinMode(outputPins[i], OUTPUT);
    digitalWrite(outputPins[i], HIGH);  // off (active low)
  }

  delay(500);
  // setup eeprom
  EEPROM.begin(EEPROM_SIZE);

  delay(500);

  // check first byte to detect erased flash
  if (EEPROM.read(0) == 0xFF) {
    Serial.println("EEPROM empty — loading defaults");
    loadDefaults();  // writes clean config + checksum
  } else {
    if (!loadConfig()) {
      Serial.println("Invalid checksum — loading defaults");
      loadDefaults();
    } else {
      Serial.println("Config loaded from EEPROM.");
    }
  }

  delay(50);  // small debounce

  if (digitalRead(BUTTON_PIN) == LOW) {
    Serial.println("Boot button pressed - starting captive portal (AP mode)...");

    setupWifiApDns();
    setupWebServer();
    captiveActive = true;
    Serial.println("Started captive portal (AP mode)!");
  }
}

// ==================== LOOP ====================

void loop() {
  if (captiveActive) {
    // Serial.println("CAPTIVE PORTAL");

    dnsServer.processNextRequest();
    server.handleClient();

    return;
  }

  handleOperationMode();
}
