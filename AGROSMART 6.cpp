#include <SPI.h>
#include <LoRa.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>
#include <DHT.h>

// LoRa pins
#define SS   5
#define RST  14
#define DIO0 33
#define BAND 433E6

// Sensor pins
#define DHTPIN       4
#define DHTTYPE      DHT11
#define MOTION_PIN   27
#define FLAME_PIN    25
#define SOUND_PIN    34
#define SMOKE_PIN    35

// GPS pins
#define GPS_RX 16
#define GPS_TX 17

DHT dht(DHTPIN, DHTTYPE);
TinyGPSPlus gps;
HardwareSerial gpsSerial(2);

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(MOTION_PIN, INPUT);
  pinMode(FLAME_PIN, INPUT);
  dht.begin();

  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);

  SPI.begin(18, 19, 23, SS);   // SCK, MISO, MOSI, SS
  LoRa.setPins(SS, RST, DIO0);

  if (!LoRa.begin(BAND)) {
    Serial.println("LoRa init failed");
    while (1);
  }

  Serial.println("Livestock LoRa Transmitter Ready");
}

void loop() {
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }

  float temp = dht.readTemperature();
  int motionValue = digitalRead(MOTION_PIN);
  int flameValue = digitalRead(FLAME_PIN);
  int soundValue = analogRead(SOUND_PIN);
  int smokeValue = analogRead(SMOKE_PIN);

  String latStr = "0";
  String lonStr = "0";

  if (gps.location.isValid()) {
    latStr = String(gps.location.lat(), 6);
    lonStr = String(gps.location.lng(), 6);
  }

  String tempStr = "0";
  if (!isnan(temp)) {
    tempStr = String(temp, 1);
  }

  String message = "TEMP:" + tempStr +
                   ",MOTION:" + String(motionValue) +
                   ",FLAME:" + String(flameValue) +
                   ",SOUND:" + String(soundValue) +
                   ",SMOKE:" + String(smokeValue) +
                   ",LAT:" + latStr +
                   ",LON:" + lonStr;

  LoRa.beginPacket();
  LoRa.print(message);
  LoRa.endPacket();

  Serial.print("Sent: ");
  Serial.println(message);

  delay(3000);
}