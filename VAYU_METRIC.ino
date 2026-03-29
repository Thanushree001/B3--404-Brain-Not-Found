#include <WiFi.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME680.h>

const char* ssid = "manu";
const char* password = "11072026";

const char* host = "airpollutionmap-39547-default-rtdb.asia-southeast1.firebasedatabase.app";

WebServer server(80);
WiFiClientSecure client;

Adafruit_BME680 bme;
HardwareSerial pmsSerial(2);

#define SD_CS 5
bool sdWorking = false;

int pm1_0 = 0, pm2_5 = 0, pm10 = 0;
int aqi = 0;

float latitude = 0, longitude = 0;

int calculateAQI(int pm) {
  if (pm <= 30) return map(pm, 0, 30, 0, 50);
  else if (pm <= 60) return map(pm, 31, 60, 51, 100);
  else if (pm <= 90) return map(pm, 61, 90, 101, 200);
  else if (pm <= 120) return map(pm, 91, 120, 201, 300);
  else if (pm <= 250) return map(pm, 121, 250, 301, 400);
  else return map(pm, 251, 500, 401, 500);
}

void initSD() {
  if (!SD.begin(SD_CS)) {
    sdWorking = false;
    return;
  }

  if (SD.cardType() == CARD_NONE) {
    sdWorking = false;
    return;
  }

  sdWorking = true;

  if (!SD.exists("/data.csv")) {
    File file = SD.open("/data.csv", FILE_WRITE);
    if (file) {
      file.println("Time,PM2.5,AQI,Lat,Lon");
      file.close();
    }
  }
}

void saveToSD() {
  if (!sdWorking) return;

  File file = SD.open("/data.csv", FILE_APPEND);
  if (!file) return;

  file.print(millis());
  file.print(",");
  file.print(pm2_5);
  file.print(",");
  file.print(aqi);
  file.print(",");
  file.print(latitude, 6);
  file.print(",");
  file.println(longitude, 6);

  file.close();
}

void handleLocation() {
  if (server.hasArg("lat") && server.hasArg("lon")) {
    latitude = server.arg("lat").toFloat();
    longitude = server.arg("lon").toFloat();
  }
  server.send(200, "text/plain", "OK");
}

void readPMS() {
  if (pmsSerial.available() >= 32) {
    if (pmsSerial.read() == 0x42 && pmsSerial.read() == 0x4D) {
      uint8_t buffer[30];
      pmsSerial.readBytes(buffer, 30);

      pm1_0 = (buffer[4] << 8) | buffer[5];
      pm2_5 = (buffer[6] << 8) | buffer[7];
      pm10  = (buffer[8] << 8) | buffer[9];
    }
  }
}

void readBME() {
  if (!bme.performReading()) {
  }
}

void sendToFirebase() {
  if (WiFi.status() != WL_CONNECTED) {
    saveToSD();
    return;
  }

  if (!client.connect(host, 443)) {
    saveToSD();
    return;
  }

  String url = "/data.json";

  String json = "{";
  json += "\"latitude\":" + String(latitude, 6) + ",";
  json += "\"longitude\":" + String(longitude, 6) + ",";
  json += "\"pm2_5\":" + String(pm2_5) + ",";
  json += "\"aqi\":" + String(aqi);
  json += "}";

  client.println("POST " + url + " HTTP/1.1");
  client.println("Host: " + String(host));
  client.println("Content-Type: application/json");
  client.print("Content-Length: ");
  client.println(json.length());
  client.println();
  client.println(json);

  saveToSD();

  while (client.connected()) {
    String line = client.readStringUntil('\n');
    if (line == "\r") break;
  }

  client.stop();
}

void printData() {
  Serial.println("\n===== DATA =====");

  Serial.print("PM2.5: "); Serial.println(pm2_5);
  Serial.print("AQI: "); Serial.println(aqi);
  Serial.print("Temp: "); Serial.println(bme.temperature);
  Serial.print("Lat: "); Serial.println(latitude, 6);
  Serial.print("Lon: "); Serial.println(longitude, 6);

  if (aqi <= 50) Serial.println("GOOD");
  else if (aqi <= 100) Serial.println("SATISFACTORY");
  else if (aqi <= 200) Serial.println("MODERATE");
  else if (aqi <= 300) Serial.println("POOR");
  else if (aqi <= 400) Serial.println("VERY POOR");
  else Serial.println("SEVERE");
}

void setup() {
  Serial.begin(115200);

  pmsSerial.begin(9600, SERIAL_8N1, 16, 17);

  if (!bme.begin()) {
    while (1);
  }

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  client.setInsecure();

  server.on("/location", handleLocation);
  server.begin();

  initSD();
}

void loop() {
  server.handleClient();

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(ssid, password);
  }

  readPMS();
  readBME();

  aqi = calculateAQI(pm2_5);

  printData();
  sendToFirebase();

  delay(5000);
}