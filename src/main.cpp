// ============================================================
//  CLEANED AIR SYSTEM — ESP32 + Firebase Cloud Integration
//  University of Rwanda — Dept. of Computer & Software Eng.
//  Proponents: ISHIMWE KARANGWA Cyrille & NIYONKURU Olivier
//
//  Hardware:
//    - ESP32 DevKit
//    - MQ-7 CO sensor (before catalytic converter) → GPIO 34
//    - MQ-7 CO sensor (after catalytic converter)  → GPIO 35
//    - LCD 16x2 I2C → SDA=GPIO21, SCL=GPIO22
//    - Green LED  → GPIO 25
//    - Yellow LED → GPIO 26
//    - Red LED    → GPIO 27
//    - Buzzer     → GPIO 14
// ============================================================

#include <Arduino.h>
#include <WiFi.h>
#include <FirebaseESP32.h>
#include <LiquidCrystal_I2C.h>
#include <ArduinoJson.h>
#include <Wire.h>

// ============================================================
// >>>  REPLACE THESE WITH YOUR OWN CREDENTIALS  <<<
// ============================================================
#define WIFI_SSID        "Wokwi-GUEST"
#define WIFI_PASSWORD    ""
#define FIREBASE_HOST    "https://cleanairsystem-75eac-default-rtdb.firebaseio.com/"
#define FIREBASE_AUTH    "GIbBfUtk5VeQuKXik3SfQFfb5sg2AMmmg6Q0w9uh"
// ============================================================

// --- Pin Definitions (ESP32) ---
#define SENSOR_BEFORE    34
#define SENSOR_AFTER     35
#define LED_GREEN        25
#define LED_YELLOW       26
#define LED_RED          27
#define BUZZER_PIN       14

// --- LCD I2C ---
LiquidCrystal_I2C lcd(0x27, 16, 2);

// --- Firebase Objects ---
FirebaseData   fbData;
FirebaseAuth   fbAuth;
FirebaseConfig fbConfig;

// --- Constants ---
const int THRESHOLD_WARN  = 300;
const int THRESHOLD_ALERT = 400;
const int MAX_CO_PPM      = 1000;

// --- State Variables ---
int   co_before     = 0;
int   co_after      = 0;
int   efficiency    = 0;
int   readingCount  = 0;
bool  filterError   = false;
bool  wifiConnected = false;
bool  fbConnected   = false;

unsigned long lastSend    = 0;
unsigned long lastDisplay = 0;
bool showScreen2          = false;
unsigned long startMs     = 0;

// ============================================================
// FORWARD DECLARATIONS — required for PlatformIO/C++
// ============================================================
void bootScreen();
void connectWiFi();
void connectFirebase();
void updateLEDs();
void updateBuzzer();
void updateLCD();
void sendToFirebase();
void printSerial();
String getStatus();

// ============================================================
void bootScreen() {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Cleaned Air Sys ");
  lcd.setCursor(0, 1); lcd.print("UR CST -- 2026  ");
  delay(1000);

  digitalWrite(LED_GREEN,  HIGH); delay(300);
  digitalWrite(LED_YELLOW, HIGH); delay(300);
  digitalWrite(LED_RED,    HIGH); delay(300);
  tone(BUZZER_PIN, 900, 150);
  delay(300);
  noTone(BUZZER_PIN);
  digitalWrite(LED_GREEN,  LOW);
  digitalWrite(LED_YELLOW, LOW);
  digitalWrite(LED_RED,    LOW);

  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("ESP32 Online    ");
  lcd.setCursor(0, 1); lcd.print("Initializing... ");
  delay(1500);
  lcd.clear();
}

// ============================================================
void setup() {
  Serial.begin(115200);

  pinMode(LED_GREEN,  OUTPUT);
  pinMode(LED_YELLOW, OUTPUT);
  pinMode(LED_RED,    OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  Wire.begin(21, 22);
  delay(50);
  lcd.init();
  lcd.init();
  lcd.backlight();

  bootScreen();
  startMs = millis();

  connectWiFi();
  connectFirebase();
}

// ============================================================
void loop() {
  unsigned long now = millis();

  if (now - lastSend >= 5000) {
    lastSend = now;
    readingCount++;

    int rawBefore = analogRead(SENSOR_BEFORE);
    int rawAfter  = analogRead(SENSOR_AFTER);

    co_before = map(rawBefore, 0, 4095, 0, MAX_CO_PPM);
    co_after  = map(rawAfter,  0, 4095, 0, MAX_CO_PPM);

    filterError = (co_after >= co_before - 5 && co_before > 20);

    if (co_before > 0 && !filterError) {
      efficiency = (int)(((float)(co_before - co_after) / co_before) * 100.0);
      efficiency = constrain(efficiency, 0, 100);
    } else {
      efficiency = 0;
    }

    updateLEDs();
    updateBuzzer();
    updateLCD();
    sendToFirebase();
    printSerial();
  }
}

// ============================================================
void connectWiFi() {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Connecting WiFi");
  lcd.setCursor(0, 1); lcd.print(WIFI_SSID);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    Serial.println("\nWiFi connected: " + WiFi.localIP().toString());
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("WiFi Connected!");
    lcd.setCursor(0, 1); lcd.print(WiFi.localIP().toString());
    delay(2000);
  } else {
    wifiConnected = false;
    Serial.println("\nWiFi FAILED - running offline");
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("WiFi FAILED");
    lcd.setCursor(0, 1); lcd.print("Offline mode");
    delay(2000);
  }
}

// ============================================================
void connectFirebase() {
  if (!wifiConnected) return;

  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Connecting...");
  lcd.setCursor(0, 1); lcd.print("Firebase DB");

  fbConfig.host = FIREBASE_HOST;
  fbConfig.signer.tokens.legacy_token = FIREBASE_AUTH;

  Firebase.begin(&fbConfig, &fbAuth);
  Firebase.reconnectWiFi(true);

  if (Firebase.ready()) {
    fbConnected = true;
    Serial.println("Firebase connected!");
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("Firebase OK!");
    lcd.setCursor(0, 1); lcd.print("System Ready");
    tone(BUZZER_PIN, 800, 200);
    delay(2000);
  } else {
    fbConnected = false;
    Serial.println("Firebase FAILED");
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("Firebase FAILED");
    lcd.setCursor(0, 1); lcd.print("Check credentials");
    delay(2000);
  }
}

// ============================================================
String getStatus() {
  if (filterError)                return "FILTER_ERROR";
  if (co_after > THRESHOLD_ALERT) return "DANGER";
  if (co_after > THRESHOLD_WARN)  return "WARNING";
  return                                 "SAFE";
}

// ============================================================
void updateLEDs() {
  digitalWrite(LED_GREEN,  LOW);
  digitalWrite(LED_YELLOW, LOW);
  digitalWrite(LED_RED,    LOW);

  if (filterError || co_after > THRESHOLD_ALERT) {
    digitalWrite(LED_RED, HIGH);
  } else if (co_after > THRESHOLD_WARN) {
    digitalWrite(LED_YELLOW, HIGH);
  } else {
    digitalWrite(LED_GREEN, HIGH);
  }
}

// ============================================================
void updateBuzzer() {
  if (co_after > THRESHOLD_ALERT || filterError) {
    tone(BUZZER_PIN, 1000, 300);
  } else {
    noTone(BUZZER_PIN);
  }
}

// ============================================================
void updateLCD() {
  unsigned long now = millis();
  if (now - lastDisplay >= 4000) {
    lastDisplay = now;
    showScreen2 = !showScreen2;
    lcd.clear();
  }

  if (!showScreen2) {
    lcd.setCursor(0, 0);
    lcd.print("BEF:");
    lcd.print(co_before);
    lcd.print("ppm      ");
    lcd.setCursor(0, 1);
    lcd.print("AFT:");
    lcd.print(co_after);
    lcd.print("ppm      ");
  } else {
    lcd.setCursor(0, 0);
    if (filterError) {
      lcd.print("!! FILTER ERROR!");
    } else {
      lcd.print("Eff:");
      lcd.print(efficiency);
      lcd.print("% ");
      lcd.print(wifiConnected ? "WiFi:OK " : "WiFi:OFF");
    }
    lcd.setCursor(0, 1);
    lcd.print(getStatus());
    lcd.print(" #");
    lcd.print(readingCount);
  }
}

// ============================================================
void sendToFirebase() {
  if (!fbConnected || !wifiConnected) {
    Serial.println("[Firebase] Skipped - not connected");
    return;
  }

  long uptimeSec = millis() / 1000;
  String status  = getStatus();
  String path    = "/readings/" + String(readingCount);

  FirebaseJson json;
  json.set("reading_id",  readingCount);
  json.set("co_before",   co_before);
  json.set("co_after",    co_after);
  json.set("efficiency",  efficiency);
  json.set("status",      status);
  json.set("filter_ok",   !filterError);
  json.set("uptime_s",    uptimeSec);

  if (Firebase.setJSON(fbData, path, json)) {
    Serial.println("[Firebase] Sent: " + path);
    Firebase.setJSON(fbData, "/latest", json);
    Firebase.setInt(fbData,   "/stats/total_readings", readingCount);
    Firebase.setFloat(fbData, "/stats/avg_efficiency", efficiency);
  } else {
    Serial.println("[Firebase] Error: " + fbData.errorReason());
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("DB Send Error!");
    lcd.setCursor(0, 1); lcd.print(fbData.errorReason().substring(0, 16));
    delay(1000);
  }
}

// ============================================================
void printSerial() {
  Serial.println("================================");
  Serial.println("Reading #" + String(readingCount));
  Serial.println("CO Before : " + String(co_before) + " ppm");
  Serial.println("CO After  : " + String(co_after)  + " ppm");
  Serial.println("Efficiency: " + String(efficiency) + "%");
  Serial.println("Status    : " + getStatus());
  Serial.println("WiFi      : " + String(wifiConnected ? "Connected" : "Offline"));
  Serial.println("Firebase  : " + String(fbConnected  ? "Connected" : "Offline"));
  Serial.println("================================");
}