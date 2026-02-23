//As of February 10, 2026

#include "EmonLib.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <time.h>
#include <ArduinoJson.h>

const char* ssid = "RDFFLFI GUEST";
const char* password = "RDFguest";

// const char* ssid = "HONOR X7c";
// const char* password = "r2d21993";

//Firebase
const char* firebaseHost = "https://adunotest-e49e9-default-rtdb.asia-southeast1.firebasedatabase.app";
const char* firebaseAuth = "AIzaSyDWzq1V-dVsMJSdAnMG0VtITDG8-SCVpZQ";



//API 
const char* apiUrl = "https://10.10.10.27:5001/api/EmergencyLogger"; // your API endpoint
const char* apiKey = "1qijuWY85BL6rWFAH3b49qHqvMjfVohk";                  // your API key

#define DEVICE_ID 110001
#define SENSOR_PIN 34

#define ASSUMED_VOLTAGE 220.0
#define POWER_FACTOR 0.85 

const int buzzerPin = 26;
const int ledPin = 27;

//Green
const int BUTTON_PIN = 5;

//Orange
const int button_Led = 2;

//Power Indicator (Yellow) 
const int PowerLed = 33;

//WiFi Indicator (Blue/Green)
const int WifiLed = 25;

EnergyMonitor emon1;

const double ZERO_THRESHOLD = 0.10;


bool previousButtonState = LOW;  

void setup() {
  pinMode(buzzerPin, OUTPUT);
  pinMode(ledPin, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(button_Led, OUTPUT);

  pinMode(PowerLed, OUTPUT);
  pinMode(WifiLed, OUTPUT);

  digitalWrite(PowerLed, HIGH);
  digitalWrite(WifiLed, LOW);

  Serial.begin(9600);

  Serial.println("Connecting to WiFi...");
  WiFi.begin(ssid, password);
  
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(WifiLed, HIGH);
    delay(250);
    digitalWrite(WifiLed, LOW);
    delay(250);
    Serial.print(".");
  }
  
  digitalWrite(WifiLed, HIGH);
  Serial.println("\nWiFi connected!");


    Serial.println("Connected to WiFi!");
    Serial.print("Arduino IP: ");
    Serial.println(WiFi.localIP());  

  // Sync time with NTP
  configTime(0, 0, "pool.ntp.org");

  time_t now;
  unsigned long start = millis();
  while ((now = time(nullptr)) < 100000) {
    if (millis() - start > 5000) {
      Serial.println("NTP sync failed, continuing...");
      break;
    }
    delay(100);
  }

  // Initialize CT sensor
  emon1.current(SENSOR_PIN, 2.0);
}

void loop() {
  double Irms = emon1.calcIrms(1480);
  
  // Check emergency button status
  checkEmergencyButton();
  
  bool Status = true;
  bool IsArchive = false;

  // Calculate power
  double power = ASSUMED_VOLTAGE * Irms * POWER_FACTOR;
 
  // Update WiFi LED status in real-time
  updateWiFiLED();

  Serial.printf("Device %d | Current: %.2f A | Power: %.2f W | Status: %d\n", 
                DEVICE_ID, Irms, power, Status);


  sendToFirebase(DEVICE_ID, Irms, power,IsArchive, Status,previousButtonState);

  delay(1000);
}

// Separated function to check emergency button state
void checkEmergencyButton() {
  int buttonState = digitalRead(BUTTON_PIN);
  
  Serial.print("Raw button state: ");
  Serial.println(buttonState);

  bool emergencyAlert = (buttonState == LOW);

  // Button pressed LED indicator
  if(emergencyAlert) {
    digitalWrite(button_Led, previousButtonState);
  }
  else {
    digitalWrite(button_Led, previousButtonState);
  }

  // Detect button press (transition from HIGH to LOW)
  if(buttonState == LOW && previousButtonState == HIGH) {
    Serial.println("========================================");
    Serial.println("   EMERGENCY BUTTON PRESSED! SENDING...  ");
    Serial.println("========================================");
    
    // Send emergency alert immediately
    sendEmergencyAlert(DEVICE_ID);

    
  }

  previousButtonState = !buttonState;
  postEmergencyLogger(DEVICE_ID);
}

// Separated function to update WiFi LED indicator
void updateWiFiLED() {
  if(WiFi.status() == WL_CONNECTED) {
    digitalWrite(WifiLed, HIGH);  // Solid ON when connected
  }
  else {
    // Blink when disconnected
    digitalWrite(WifiLed, !digitalRead(WifiLed));
  }
}

// EMERGENCY ALERT - Set emergency_alert to 1 with timestamp
void sendEmergencyAlert(int device_id) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;

    
    // Update the same endpoint with emergency fields
    String url = String(firebaseHost) + "/analogValue/" + String(device_id) + ".json?auth=" + firebaseAuth;
    http.begin(url);
    http.addHeader("Content-Type", "application/json");

    long emergency_timestamp = time(nullptr);  // Unix timestamp (seconds)
    // Only update emergency-related fields
    String jsonData = "{";
    jsonData += "\"emergency_alert\": 1,";
    jsonData += "\"emergency_timestamp\": " + String(emergency_timestamp);
    jsonData += "}";

    Serial.println("Emergency Data: " + jsonData);
    
    int httpResponseCode = http.PATCH(jsonData);

    if (httpResponseCode > 0) {
      Serial.printf("✓ EMERGENCY ALERT SET TO 1 (%d)\n", httpResponseCode);
    } else {
      Serial.printf("✗ Emergency Alert Error: %s\n", http.errorToString(httpResponseCode).c_str());
    }

    http.end();
    Serial.println("========================================\n");
  } else {
    Serial.println("WiFi not connected - Emergency alert not sent!");
  }
}


void postEmergencyLogger(int device_id) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WiFi not connected!");
        return;
    }
    
    HTTPClient http;
    http.begin(apiUrl);
    http.addHeader("Content-Type", "application/json");
    http.addHeader("x-api-key", apiKey);
    
    StaticJsonDocument<128> doc;
    doc["deviceId"] = String(device_id);
    
    String jsonData;
    serializeJson(doc, jsonData);
     
    int httpResponseCode = http.POST(jsonData);
    
    if (httpResponseCode > 0) {
        String response = http.getString();
        Serial.printf("Response code: %d\n", httpResponseCode);
        Serial.println("Response body: " + response);
    } else {
        Serial.printf("Error: %s\n", http.errorToString(httpResponseCode).c_str());
    }
    
    http.end();
}


void sendToFirebase(int device_id, float current, float power,bool IsArchive, bool Status,bool previousButtonState) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;

    long last_update = time(nullptr);  // Unix timestamp (seconds)
    String url = String(firebaseHost) + "/analogValue/" + String(device_id) + ".json?auth=" + firebaseAuth;
    http.begin(url);
    http.addHeader("Content-Type", "application/json");

    // Only update sensor data fields, NOT emergency_alert
    String jsonData = "{";
    jsonData += "\"device_id\": " + String(device_id) + ",";
    jsonData += "\"current\": " + String(current, 2) + ",";
    jsonData += "\"power\": " + String(power, 2) + ",";
    jsonData += "\"last_update\": " + String(last_update) + ",";
    jsonData += "\"emergency_alert\": " + String(previousButtonState) + ",";
    jsonData += "\"is_archive\": " + String(IsArchive) + ",";
    jsonData += "\"status\": " + String(Status);    
    jsonData += "}";
    
    int httpResponseCode = http.PATCH(jsonData);

    if (httpResponseCode > 0) {
      Serial.printf("Firebase Updated (%d)\n", httpResponseCode);
    } else {
      Serial.printf("Error: %s\n", http.errorToString(httpResponseCode).c_str());
    }

    http.end();
  }
}