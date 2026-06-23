#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ModbusMaster.h>

#define SS 5
#define RST 14
#define DIO0 33
#define BAND 433E6

#define SOIL_PIN 34
#define SMOKE_PIN 35
#define BUZZER_PIN 25
#define VALVE_PIN 26

// NPK pins
#define MAX485_DE_RE 4
#define MAX485_RX 16
#define MAX485_TX 17

const char* ssid = "SIVA";
const char* password = "123456789";

const char* sendUrl = "http://172.28.133.124:5000/data";
const char* controlUrl = "http://172.28.133.124:5000/control";

int soilThreshold = 2000;

String livestockRaw = "";
int loraRSSI = 0;

String mode = "AUTO";
String valveCommand = "OFF";

ModbusMaster node;

uint16_t nitrogen = 0;
uint16_t phosphorus = 0;
uint16_t potassium = 0;

void preTransmission() {
  digitalWrite(MAX485_DE_RE, HIGH);
}

void postTransmission() {
  digitalWrite(MAX485_DE_RE, LOW);
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);
  delay(1000);

  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");

  int count = 0;
  while (WiFi.status() != WL_CONNECTED && count < 40) {
    delay(500);
    Serial.print(".");
    count++;
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected");
    Serial.print("ESP32 IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.print("WiFi FAILED, status = ");
    Serial.println(WiFi.status());
  }
}

void getControlFromServer() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(controlUrl);

    int code = http.GET();

    if (code > 0) {
      String response = http.getString();
      Serial.print("Control Data: ");
      Serial.println(response);

      int commaIndex = response.indexOf(',');
      if (commaIndex > 0) {
        mode = response.substring(0, commaIndex);
        valveCommand = response.substring(commaIndex + 1);
        valveCommand.trim();
      }
    } else {
      Serial.println("Failed to get control data");
    }

    http.end();
  }
}

void readNPK() {
  uint8_t result;

  result = node.readHoldingRegisters(0x001E, 3); // common NPK register start

  if (result == node.ku8MBSuccess) {
    nitrogen = node.getResponseBuffer(0);
    phosphorus = node.getResponseBuffer(1);
    potassium = node.getResponseBuffer(2);

    Serial.print("Nitrogen: ");
    Serial.println(nitrogen);
    Serial.print("Phosphorus: ");
    Serial.println(phosphorus);
    Serial.print("Potassium: ");
    Serial.println(potassium);
  } else {
    Serial.println("NPK read failed");
  }
}

void sendToRaspberryPi(int soilValue, int smokeValue, int valveState) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(sendUrl);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    String postData =
      "livestock=" + livestockRaw +
      "&rssi=" + String(loraRSSI) +
      "&soil=" + String(soilValue) +
      "&crop_smoke=" + String(smokeValue) +
      "&valve=" + String(valveState) +
      "&mode=" + mode +
      "&nitrogen=" + String(nitrogen) +
      "&phosphorus=" + String(phosphorus) +
      "&potassium=" + String(potassium);

    int code = http.POST(postData);

    Serial.print("HTTP Response: ");
    Serial.println(code);

    if (code > 0) {
      String response = http.getString();
      Serial.print("Server reply: ");
      Serial.println(response);
    } else {
      Serial.println("POST failed");
    }

    http.end();
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(VALVE_PIN, OUTPUT);

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(VALVE_PIN, LOW);

  // NPK setup
  pinMode(MAX485_DE_RE, OUTPUT);
  digitalWrite(MAX485_DE_RE, LOW);

  Serial2.begin(9600, SERIAL_8N1, MAX485_RX, MAX485_TX);
  node.begin(1, Serial2); // sensor ID usually 1
  node.preTransmission(preTransmission);
  node.postTransmission(postTransmission);

  Serial.println("Crop Master Starting...");

  SPI.begin(18, 19, 23, SS);
  LoRa.setPins(SS, RST, DIO0);

  if (!LoRa.begin(BAND)) {
    Serial.println("LoRa init failed");
    while (1);
  }

  LoRa.setSyncWord(0xF3);
  LoRa.enableCrc();

  Serial.println("LoRa Ready");

  connectWiFi();
}

void loop() {
  int packetSize = LoRa.parsePacket();

  if (packetSize > 0) {
    livestockRaw = "";
    while (LoRa.available()) {
      livestockRaw += (char)LoRa.read();
    }
    loraRSSI = LoRa.packetRssi();
  }

  int soilValue = analogRead(SOIL_PIN);
  int smokeValue = analogRead(SMOKE_PIN);
  int valveState = 0;

  getControlFromServer();
  readNPK();

  if (smokeValue > 1000) {
    digitalWrite(BUZZER_PIN, HIGH);
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }

  if (mode == "AUTO") {
    if (soilValue > soilThreshold) {
      digitalWrite(VALVE_PIN, HIGH);
      valveState = 1;
    } else {
      digitalWrite(VALVE_PIN, LOW);
      valveState = 0;
    }
  } else if (mode == "MANUAL") {
    if (valveCommand == "ON") {
      digitalWrite(VALVE_PIN, HIGH);
      valveState = 1;
    } else {
      digitalWrite(VALVE_PIN, LOW);
      valveState = 0;
    }
  }

  Serial.println("=========== MASTER SERIAL OUTPUT ===========");
  Serial.print("Livestock Data: ");
  Serial.println(livestockRaw);
  Serial.print("RSSI: ");
  Serial.println(loraRSSI);
  Serial.print("Soil Value: ");
  Serial.println(soilValue);
  Serial.print("Crop Smoke Value: ");
  Serial.println(smokeValue);
  Serial.print("Nitrogen: ");
  Serial.println(nitrogen);
  Serial.print("Phosphorus: ");
  Serial.println(phosphorus);
  Serial.print("Potassium: ");
  Serial.println(potassium);
  Serial.print("Buzzer: ");
  Serial.println(smokeValue > 1000 ? "ON" : "OFF");
  Serial.print("Mode: ");
  Serial.println(mode);
  Serial.print("Valve Command: ");
  Serial.println(valveCommand);
  Serial.print("Valve: ");
  Serial.println(valveState == 1 ? "ON" : "OFF");
  Serial.println("============================================");

  sendToRaspberryPi(soilValue, smokeValue, valveState);

  delay(2000);
}
