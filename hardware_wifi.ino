#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <TinyGPSPlus.h>

Preferences preferences;

// The TinyGPSPlus object
TinyGPSPlus gps;

HardwareSerial GPS(1); // UART1 

// =============================================
// CONFIGURATION - UPDATE THESE VALUES
// =============================================
// const char* WIFI_SSID = "UAS_CONNECT";
// const char* WIFI_PASSWORD = "uas@vtol";
const char* WIFI_SSID = "NODE";
const char* WIFI_PASSWORD = "11110000";
const char* BASE_URL = "https://geotrace-backend.onrender.com";
// const char* IMEI = "863576049267441";  // Your device IMEI
const char* IMEI = "865992037856962";  // Your device IMEI

// Update interval in milliseconds (2 minutes = 120000ms)
const unsigned long UPDATE_INTERVAL = 40000;

// GPS validation settings
const unsigned long GPS_TIMEOUT = 30000; // 30 seconds to get valid GPS fix
const int MIN_SATELLITES = 4; // Minimum satellites for reliable fix

// =============================================
// GLOBAL VARIABLES
// =============================================
String apiKey = "";
String trackerId = "";
bool isAuthenticated = false;
unsigned long lastUpdateTime = 0;

#define LED_PIN 23
#define SERIAL_BAUD 115200
#define GPS_BAUD 9600 

void setup() {
  preferences.begin("my-app", false);
  Serial.begin(SERIAL_BAUD);
  GPS.begin(GPS_BAUD, SERIAL_8N1, 25, 26);
  delay(1000); // Give the module time to initialize
  
  apiKey = preferences.getString("apiKey", "");
  pinMode(LED_PIN, OUTPUT);
  
  // LED blink sequence on startup
  for (int i = 0; i < 5; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(1000);
    digitalWrite(LED_PIN, LOW);
    delay(1000);
  }
  
  Serial.println("\n=== ESP32 Tracker Started ===");
  
  // Connect to WiFi
  connectToWiFi();
  // apiKey = "";
  // Make handshake and get api key
  int attempts = 0;
  const int maxAttempts = 5;

  while (apiKey == "" && attempts < maxAttempts) {
    Serial.print("Handshake attempt ");
    Serial.println(attempts + 1);
    if (performHandshake()) {
      Serial.println("Handshake successful!");
      break;
    } else {
      Serial.println("Handshake failed. Retrying...");
      attempts++;
      delay(8000);
    }
  }
  
  if (apiKey == "") {
    Serial.println("Handshake could not be completed. System halted.");
    while (true); // stop here
  }
  
  Serial.println("Waiting for GPS fix...");
}

void loop() {
  // Continuously feed GPS data
  while (GPS.available() > 0) {
    gps.encode(GPS.read());
  }
  
  unsigned long currentTime = millis();
  
  // Check if 2 minutes have passed since last update
  if (currentTime - lastUpdateTime >= UPDATE_INTERVAL) {
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n--- Attempting Location Update ---");
      
      // Try to get valid GPS coordinates
      if (getValidGPSLocation()) {
        float latitude = gps.location.lat();
        float longitude = gps.location.lng();
        
        Serial.print("Valid GPS fix obtained: ");
        Serial.print(latitude, 6);
        Serial.print(", ");
        Serial.println(longitude, 6);
        
        updateTrackerLocation(latitude, longitude);
        lastUpdateTime = currentTime;
      } else {
        Serial.println("Failed to get valid GPS location. Will retry next cycle.");
        // Still update lastUpdateTime to avoid rapid retries
        lastUpdateTime = currentTime;
      }
    } else {
      Serial.println("WiFi disconnected. Reconnecting...");
      connectToWiFi();
    }
  }
  
  // Small delay to prevent watchdog timer issues
  delay(100);
}

// =============================================
// GPS LOCATION VALIDATION
// =============================================
bool getValidGPSLocation() {
  Serial.println("Checking GPS status...");
  
  unsigned long startTime = millis();
  
  // Wait for valid GPS fix or timeout
  while (millis() - startTime < GPS_TIMEOUT) {
    while (GPS.available() > 0) {
      gps.encode(GPS.read());
    }
    
    // Check if we have a valid location
    if (gps.location.isValid() && gps.location.age() < 2000) {
      int satellites = gps.satellites.value();
      
      Serial.print("GPS Fix obtained! Satellites: ");
      Serial.println(satellites);
      Serial.print("Location age: ");
      Serial.print(gps.location.age());
      Serial.println(" ms");
      Serial.print("HDOP: ");
      Serial.println(gps.hdop.hdop());
      
      // Check if we have enough satellites for reliable fix
      if (satellites >= MIN_SATELLITES) {
        Serial.println("GPS location validated!");
        return true;
      } else {
        Serial.print("Not enough satellites (");
        Serial.print(satellites);
        Serial.print("/");
        Serial.print(MIN_SATELLITES);
        Serial.println("). Waiting...");
      }
    }
    
    // Show GPS status every 5 seconds
    if ((millis() - startTime) % 5000 < 100) {
      displayGPSStatus();
    }
    
    delay(100);
  }
  
  Serial.println("GPS timeout - no valid fix obtained");
  displayGPSStatus();
  return false;
}

// =============================================
// DISPLAY GPS STATUS
// =============================================
void displayGPSStatus() {
  Serial.println("\n--- GPS Status ---");
  Serial.print("Satellites: ");
  if (gps.satellites.isValid()) {
    Serial.println(gps.satellites.value());
  } else {
    Serial.println("N/A");
  }
  
  Serial.print("HDOP: ");
  if (gps.hdop.isValid()) {
    Serial.println(gps.hdop.hdop());
  } else {
    Serial.println("N/A");
  }
  
  Serial.print("Location: ");
  if (gps.location.isValid()) {
    Serial.print(gps.location.lat(), 6);
    Serial.print(", ");
    Serial.print(gps.location.lng(), 6);
    Serial.print(" (age: ");
    Serial.print(gps.location.age());
    Serial.println(" ms)");
  } else {
    Serial.println("Invalid");
  }
  
  Serial.print("Date/Time: ");
  if (gps.date.isValid() && gps.time.isValid()) {
    Serial.print(gps.date.year());
    Serial.print("-");
    Serial.print(gps.date.month());
    Serial.print("-");
    Serial.print(gps.date.day());
    Serial.print(" ");
    Serial.print(gps.time.hour());
    Serial.print(":");
    Serial.print(gps.time.minute());
    Serial.print(":");
    Serial.println(gps.time.second());
  } else {
    Serial.println("Invalid");
  }
  
  Serial.print("Altitude: ");
  if (gps.altitude.isValid()) {
    Serial.print(gps.altitude.meters());
    Serial.println(" m");
  } else {
    Serial.println("N/A");
  }
  
  Serial.print("Speed: ");
  if (gps.speed.isValid()) {
    Serial.print(gps.speed.kmph());
    Serial.println(" km/h");
  } else {
    Serial.println("N/A");
  }
  
  Serial.print("Characters processed: ");
  Serial.println(gps.charsProcessed());
  Serial.print("Failed checksums: ");
  Serial.println(gps.failedChecksum());
  Serial.println("------------------\n");
}

// =============================================
// WIFI CONNECTION
// =============================================
void connectToWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(" Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println(" Failed!");
  }
}

// =============================================
// HANDSHAKE - GET API KEY AND TRACKER ID
// =============================================
bool performHandshake() {
  HTTPClient http;
  
  Serial.println("\n--- Performing Handshake ---");
  Serial.print("IMEI: ");
  Serial.println(IMEI);
  
  String handshakeUrl = String(BASE_URL) + "/api/trackers/handshake/";
  
  // Configure HTTP request
  http.begin(handshakeUrl);
  http.addHeader("Content-Type", "application/json");
  
  // Create JSON payload
  StaticJsonDocument<128> doc;
  doc["imei"] = IMEI;
  
  String jsonPayload;
  serializeJson(doc, jsonPayload);
  
  Serial.print("Request: ");
  Serial.println(jsonPayload);
  
  // Send POST request
  int httpResponseCode = http.POST(jsonPayload);
  
  // Handle response
  if (httpResponseCode > 0) {
    Serial.print("Response Code: ");
    Serial.println(httpResponseCode);
    
    String response = http.getString();
    Serial.print("Response: ");
    Serial.println(response);
    
    if (httpResponseCode == 200 || httpResponseCode == 201) {
      // Parse response JSON
      StaticJsonDocument<512> responseDoc;
      DeserializationError error = deserializeJson(responseDoc, response);
      
      if (!error) {
        String status = responseDoc["status"];
        
        if (status == "success") {
          apiKey = responseDoc["api_key"].as<String>();
          trackerId = responseDoc["tracker_id"].as<String>();
          Serial.println("\n Handshake successful!");
          Serial.print("API Key: ");
          Serial.println(apiKey);
          Serial.print("Tracker ID: ");
          Serial.println(trackerId);
          preferences.putString("apiKey", apiKey); 
          delay(1000);
          // Close the Preferences
          preferences.end();
          delay(1000);
          Serial.println("------------------------\n");
          isAuthenticated = true;
        } else {
          Serial.println("Handshake failed: Invalid status");
          isAuthenticated = false;
        }
      } else {
        Serial.print("JSON parsing error: ");
        Serial.println(error.c_str());
        isAuthenticated = false;
      }
    } else {
      Serial.println("Handshake failed: Invalid response code");
      isAuthenticated = false;
    }
  } else {
    Serial.print("Error: ");
    Serial.println(http.errorToString(httpResponseCode));
    isAuthenticated = false;
  }
  http.end();
  return isAuthenticated;
}

// =============================================
// UPDATE TRACKER LOCATION
// =============================================
void updateTrackerLocation(float latitude, float longitude) {
  HTTPClient http;
  Serial.println("\n--- Updating Location ---");
  Serial.print("Latitude: ");
  Serial.println(latitude, 6);
  Serial.print("Longitude: ");
  Serial.println(longitude, 6);
  
  String updateUrl = String(BASE_URL) + "/api/trackers/update_location/";
  
  // Configure HTTP request
  http.begin(updateUrl);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-API-Key", apiKey);
  
  // Create JSON payload
  StaticJsonDocument<256> doc;
  doc["latitude"] = latitude;
  doc["longitude"] = longitude;
  
  String jsonPayload;
  serializeJson(doc, jsonPayload);
  
  Serial.print("Payload: ");
  Serial.println(jsonPayload);
  
  // Send POST request
  int httpResponseCode = http.POST(jsonPayload);
  
  // Handle response
  if (httpResponseCode > 0) {
    Serial.print("Response Code: ");
    Serial.println(httpResponseCode);
    
    String response = http.getString();
    Serial.print("Response: ");
    Serial.println(response);
    
    if (httpResponseCode == 200 || httpResponseCode == 201) {
      Serial.println("Location updated successfully!");
      // Blink LED to indicate successful update
      for (int i = 0; i < 3; i++) {
        digitalWrite(LED_PIN, HIGH);
        delay(200);
        digitalWrite(LED_PIN, LOW);
        delay(200);
      }
    } else if (httpResponseCode == 401 || httpResponseCode == 403) {
      Serial.println("Authentication failed. Re-authenticating...");
      isAuthenticated = false;
    }
  } else {
    Serial.print("Error: ");
    Serial.println(http.errorToString(httpResponseCode));
  }
  
  http.end();
  Serial.println("------------------------\n");
}
