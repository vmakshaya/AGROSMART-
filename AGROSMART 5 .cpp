#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <HTTPClient.h>

#define SS    5
#define RST   14
#define DIO0  33
#define BAND  433E6

// Crop pins
#define SOIL_PIN   34
#define SMOKE_PIN  35
#define VALVE_PIN  26
#define BUZZER_PIN 25

const char* ssid = "SIVA";
const char* password = "123456789";

const char* sendUrl    = "http://172.28.133.124:5000/data";
const char* controlUrl = "http://172.28.133.124:5000/control";

// Manual / auto control
String mode = "AUTO";
String valveCommand = "OFF";
int soilThreshold = 2000;

// LoRa received values
String loraTemp   = "0";
String loraMotion = "0";
String loraFlame  = "0";
String loraSound  = "0";
String loraSmoke  = "0";
String loraLat    = "0";
String loraLon    = "0";
int loraRSSI      = 0;

// Placeholder NPK values
int nitrogen = -1;
int phosphorus = -1;
int potassium = -1;

void connectWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi connected");
  Serial.print("ESP32 IP: ");
  Serial.println(WiFi.localIP());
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

void parseLoRaData(String incoming) {
  int startIndex = 0;

  while (startIndex < incoming.length()) {
    int commaIndex = incoming.indexOf(',', startIndex);
    if (commaIndex == -1) commaIndex = incoming.length();

    String pair = incoming.substring(startIndex, commaIndex);
    int colonIndex = pair.indexOf(':');

    if (colonIndex > 0) {
      String key = pair.substring(0, colonIndex);
      String value = pair.substring(colonIndex + 1);

      if (key == "TEMP") loraTemp = value;
      else if (key == "MOTION") loraMotion = value;
      else if (key == "FLAME") loraFlame = value;
      else if (key == "SOUND") loraSound = value;
      else if (key == "SMOKE") loraSmoke = value;
      else if (key == "LAT") loraLat = value;
      else if (key == "LON") loraLon = value;
    }

    startIndex = commaIndex + 1;
  }
}

void receiveLoRaData() {
  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    String incoming = "";

    while (LoRa.available()) {
      incoming += (char)LoRa.read();
    }

    if (incoming.startsWith("TEMP")) {
      loraRSSI = LoRa.packetRssi();

      Serial.print("Received: ");
      Serial.print(incoming);
      Serial.print(" | RSSI: ");
      Serial.println(loraRSSI);

      parseLoRaData(incoming);
    }
  } else {
    Serial.println("No LoRa packet");
  }
}

void sendToRaspberryPi(int soilValue, int smokeValue, int valveState) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(sendUrl);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    String postData =
      "temp=" + loraTemp +
      "&motion=" + loraMotion +
      "&flame=" + loraFlame +
      "&sound=" + loraSound +
      "&livestock_smoke=" + loraSmoke +
      "&lat=" + loraLat +
      "&lon=" + loraLon +
      "&rssi=" + String(loraRSSI) +
      "&soil=" + String(soilValue) +
      "&crop_smoke=" + String(smokeValue) +
      "&valve=" + String(valveState) +
      "&mode=" + mode +
      "&nitrogen=" + String(nitrogen) +
      "&phosphorus=" + String(phosphorus) +
      "&potassium=" + String(potassium);

    int httpResponseCode = http.POST(postData);

    Serial.print("HTTP Response: ");
    Serial.println(httpResponseCode);

    if (httpResponseCode > 0) {
      String response = http.getString();
      Serial.print("Server reply: ");
      Serial.println(response);
    } else {
      Serial.println("POST failed");
    }

    http.end();
  } else {
    Serial.println("WiFi not connected");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(VALVE_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(VALVE_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  Serial.println("LoRa Receiver Starting...");

  connectWiFi();

  SPI.begin(18, 19, 23, SS);   // SCK, MISO, MOSI, SS
  LoRa.setPins(SS, RST, DIO0);

  if (!LoRa.begin(BAND)) {
    Serial.println("LoRa init failed");
    while (1);
  }

  Serial.println("LoRa Receiver Ready");
}

void loop() {
  receiveLoRaData();

  int soilValue = analogRead(SOIL_PIN);
  int smokeValue = analogRead(SMOKE_PIN);

  getControlFromServer();

  int valveState = 0;

  // AUTO mode
  if (mode == "AUTO") {
    if (soilValue > soilThreshold) {
      digitalWrite(VALVE_PIN, HIGH);
      valveState = 1;
      Serial.println("AUTO -> Soil Dry -> Valve ON");
    } else {
      digitalWrite(VALVE_PIN, LOW);
      valveState = 0;
      Serial.println("AUTO -> Soil Wet -> Valve OFF");
    }
  }

  // MANUAL mode
  else if (mode == "MANUAL") {
    if (valveCommand == "ON") {
      digitalWrite(VALVE_PIN, HIGH);
      valveState = 1;
      Serial.println("MANUAL -> Valve ON");
    } else {
      digitalWrite(VALVE_PIN, LOW);
      valveState = 0;
      Serial.println("MANUAL -> Valve OFF");
    }
  }

  // Smoke buzzer
  if (smokeValue > 1000) {
    digitalWrite(BUZZER_PIN, HIGH);
    Serial.println("Crop Smoke Detected -> Buzzer ON");
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }

  Serial.print("Soil: ");
  Serial.println(soilValue);
  Serial.print("Crop Smoke: ");
  Serial.println(smokeValue);
  Serial.print("Mode: ");
  Serial.println(mode);
  Serial.print("Valve Command: ");
  Serial.println(valveCommand);
  Serial.print("Valve State: ");
  Serial.println(valveState == 1 ? "ON" : "OFF");
  Serial.println("-------------------------");

  sendToRaspberryPi(soilValue, smokeValue, valveState);

  delay(3000);
}
