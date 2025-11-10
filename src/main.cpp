#include <Arduino.h>
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_SSD1306.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <NeoPixelBus.h>

// Include Firebase helpers
#include "addons/RTDBHelper.h"

#include "secrets.h"

// OLED Display Configuration
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// MPU6050 Sensor
Adafruit_MPU6050 mpu;

// RGB LED Configuration (Pin 48)
#define RGB_LED_PIN 48
#define LED_COUNT 1
NeoPixelBus<NeoRgbFeature, Neo800KbpsMethod> led(LED_COUNT, RGB_LED_PIN);

// WiFi and Time
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org");

// Firebase Objects
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// Security Variables
unsigned long lastPacketTime = 0;
int packetCount = 0;
bool underAttack = false;
String lastAttackType = "";
unsigned long attackDetectedTime = 0;
uint32_t commandSequence = 0;
unsigned long lastSensorUpdate = 0;
unsigned long lastDisplayUpdate = 0;
unsigned long lastSecurityCheck = 0;

// Network monitoring
unsigned long totalPacketsReceived = 0;
unsigned long lastPacketCount = 0;
int packetRate = 0;
int failedConnections = 0;

// Device State
String displayMessage = "IoT Security Demo";
float accelX, accelY, accelZ;
float gyroX, gyroY, gyroZ;
float temperature;
int ledR = 255, ledG = 0, ledB = 0; // Default red
bool firebaseConnected = false;
String wifiStatus = "Disconnected";
int wifiStrength = 0;

// Security Configuration
const int MAX_PACKETS_PER_SECOND = 1000; // Increased for flood detection
const int MAX_FAILED_CONNECTIONS = 5;
const unsigned long SECURITY_CHECK_INTERVAL = 1000;
const unsigned long SENSOR_UPDATE_INTERVAL = 2000;
const unsigned long DISPLAY_UPDATE_INTERVAL = 1000;

// Function Declarations
void initWiFi();
void initFirebase();
void initMPU6050();
void initOLED();
void initRGBLED();
void updateMPU6050Data();
void publishSensorData();
void handleFirebaseCommands();
void updateOLEDDisplay();
void setRGBLED(int r, int g, int b);
void securityMonitor();
void handleDetectedAttack(const String& attackType);
void implementCountermeasures();
String generateHMAC(const String& data);
bool verifyHMAC(const String& data, const String& receivedHMAC);
void displaySecurityAlert(const String& alert);
void monitorNetworkHealth();

void setup() {
  Serial.begin(115200);
  
  // Initialize components
  initOLED();
  initMPU6050();
  initRGBLED();
  initWiFi();
  initFirebase();
  
  // Set initial LED color
  setRGBLED(ledR, ledG, ledB);
  
  Serial.println("IoT Security Demo Started");
  displayMessage = "System Ready";
  
  // Start WiFi event handlers for better monitoring
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    Serial.println("WiFi disconnected - possible attack!");
    failedConnections++;
    if (failedConnections > MAX_FAILED_CONNECTIONS) {
      handleDetectedAttack("WiFi Jamming");
    }
  }, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    Serial.println("WiFi connected");
    failedConnections = 0;
  }, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_CONNECTED);
}

void loop() {
  unsigned long currentTime = millis();
  
  // Update sensor data periodically
  if (currentTime - lastSensorUpdate >= SENSOR_UPDATE_INTERVAL) {
    updateMPU6050Data();
    publishSensorData();
    lastSensorUpdate = currentTime;
  }
  
  // Handle Firebase commands
  handleFirebaseCommands();
  
  // Update display periodically
  if (currentTime - lastDisplayUpdate >= DISPLAY_UPDATE_INTERVAL) {
    updateOLEDDisplay();
    lastDisplayUpdate = currentTime;
  }
  
  // Security monitoring - CALL THIS!
  if (currentTime - lastSecurityCheck >= SECURITY_CHECK_INTERVAL) {
    securityMonitor();
    monitorNetworkHealth();
    lastSecurityCheck = currentTime;
  }
  
  // Clear attack status after 10 seconds
  if (underAttack && (currentTime - attackDetectedTime > 10000)) {
    underAttack = false;
    lastAttackType = "";
    setRGBLED(0, 255, 0); // Green when secure
  }
  
  delay(100);
}

void initWiFi() {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("Connecting WiFi");
  display.println("SSID: " + String(WIFI_SSID));
  display.display();
  
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    wifiStatus = "Connected";
    wifiStrength = WiFi.RSSI();
    Serial.println("\nWiFi Connected!");
    Serial.println("IP Address: " + WiFi.localIP().toString());
  } else {
    wifiStatus = "Failed";
    Serial.println("\nWiFi Connection Failed!");
  }
  
  timeClient.begin();
  timeClient.setTimeOffset(19800); // IST offset
}

void initFirebase() {
  // Assign Firebase API key and configuration
  config.api_key = FIREBASE_API_KEY;
  config.database_url = FIREBASE_DATABASE_URL;

  // Assign user sign in credentials
  auth.user.email = FIREBASE_USER_EMAIL;
  auth.user.password = FIREBASE_USER_PASSWORD;

  // Firebase configuration settings
  config.timeout.serverResponse = 30 * 1000; // 30 seconds
  config.timeout.sslHandshake = 10 * 1000;   // 10 seconds

  // Initialize Firebase with configuration
  Firebase.begin(&config, &auth);
  
  // Reconnect WiFi if needed
  Firebase.reconnectNetwork(true);
  
  // Set larger buffer sizes for data handling
  fbdo.setBSSLBufferSize(4096, 1024);
  fbdo.setResponseSize(2048);

  // Wait for authentication
  Serial.println("Authenticating with Firebase...");
  int authAttempts = 0;
  while (authAttempts < 15) {
    if (Firebase.ready()) {
      firebaseConnected = true;
      Serial.println("Firebase Authenticated Successfully!");
      break;
    }
    Serial.print(".");
    delay(1000);
    authAttempts++;
  }

  if (!firebaseConnected) {
    Serial.println("\nFirebase Authentication Failed!");
  }
}

// ADD THIS FUNCTION - Network Health Monitoring
void monitorNetworkHealth() {
  static unsigned long lastHealthCheck = 0;
  unsigned long currentTime = millis();
  
  if (currentTime - lastHealthCheck >= 2000) {
    // Monitor packet rate (simulated - since we can't get actual packet count easily)
    int currentRSSI = WiFi.RSSI();
    
    // Detect sudden RSSI drops (jamming)
    static int lastRSSI = currentRSSI;
    if (abs(currentRSSI - lastRSSI) > 10) { // Sudden change of 10dB
      Serial.println("RSSI fluctuation detected: " + String(currentRSSI) + "dBm");
    }
    lastRSSI = currentRSSI;
    
    // Monitor connection stability
    if (WiFi.status() != WL_CONNECTED) {
      failedConnections++;
      Serial.println("Connection lost! Count: " + String(failedConnections));
      if (failedConnections > MAX_FAILED_CONNECTIONS) {
        handleDetectedAttack("Connection Flood");
      }
    } else {
      failedConnections = 0;
    }
    
    lastHealthCheck = currentTime;
  }
}

void securityMonitor() {
  // Simulate packet rate monitoring (in real scenario, use promiscuous mode)
  unsigned long currentTime = millis();
  
  // Detect high frequency of Firebase failures (indicates network stress)
  static int errorCount = 0;
  static unsigned long lastErrorTime = 0;
  
  // This is a simplified approach - in production, use actual packet monitoring
  packetCount++;
  
  if (currentTime - lastPacketTime <= 1000) {
    if (packetCount > MAX_PACKETS_PER_SECOND) {
      handleDetectedAttack("Packet Flood");
      packetCount = 0;
    }
  } else {
    packetCount = 0;
    lastPacketTime = currentTime;
  }
  
  // Monitor Firebase connection stability
  bool currentFirebaseStatus = Firebase.ready();
  if (currentFirebaseStatus != firebaseConnected) {
    if (!currentFirebaseStatus) {
      Serial.println("Firebase connection lost - possible network attack");
      handleDetectedAttack("Service Disruption");
    }
    firebaseConnected = currentFirebaseStatus;
  }
}

// ENHANCED Attack Detection
void handleDetectedAttack(const String& attackType) {
  // Don't trigger repeatedly for same attack
  if (underAttack && (millis() - attackDetectedTime < 5000)) {
    return;
  }
  
  underAttack = true;
  lastAttackType = attackType;
  attackDetectedTime = millis();
  
  Serial.println("🚨 SECURITY ALERT: " + attackType);
  Serial.println("📡 RSSI: " + String(WiFi.RSSI()) + "dBm");
  Serial.println("📶 WiFi Status: " + String(WiFi.status()));
  
  // Visual alerts
  setRGBLED(255, 0, 0); // Red LED for attack
  
  // Flash LED for visual alert
  for(int i = 0; i < 3; i++) {
    setRGBLED(255, 0, 0);
    delay(200);
    setRGBLED(0, 0, 0);
    delay(200);
  }
  setRGBLED(255, 0, 0);
  
  displaySecurityAlert(attackType);
  
  // Send alert to Firebase
  if (Firebase.ready()) {
    String alertPath = "/devices/" + String(DEVICE_ID) + "/security/alerts";
    FirebaseJson alert;
    alert.set("type", attackType);
    alert.set("timestamp", millis());
    alert.set("severity", "High");
    alert.set("rssi", WiFi.RSSI());
    alert.set("description", "Network security breach detected");
    Firebase.RTDB.pushJSON(&fbdo, alertPath.c_str(), &alert);
  }
  
  implementCountermeasures();
}

void implementCountermeasures() {
  Serial.println("🛡️ Implementing countermeasures...");
  
  // 1. Change WiFi channel (if possible)
  Serial.println("   - Changing network strategy");
  
  // 2. Increase logging
  Serial.println("   - Increasing security monitoring");
  
  // 3. Temporary network reset
  Serial.println("   - Resetting network connection");
  WiFi.disconnect();
  delay(3000);
  WiFi.reconnect();
  
  // 4. Reinitialize Firebase
  delay(2000);
  initFirebase();
  
  Serial.println("   - Countermeasures completed");
}

// Rest of your existing functions remain the same...
void initMPU6050() {
  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050 chip");
    while (1) {
      delay(10);
    }
  }
  Serial.println("MPU6050 Found!");
  
  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
}

void initOLED() {
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    for (;;);
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("IoT Security Demo");
  display.println("Initializing...");
  display.display();
  delay(2000);
}

void initRGBLED() {
  led.Begin();
  led.Show();
}

void updateMPU6050Data() {
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  
  accelX = a.acceleration.x;
  accelY = a.acceleration.y;
  accelZ = a.acceleration.z;
  gyroX = g.gyro.x;
  gyroY = g.gyro.y;
  gyroZ = g.gyro.z;
  temperature = temp.temperature;
}

void publishSensorData() {
  if (Firebase.ready() && firebaseConnected) {
    String path = "/devices/" + String(DEVICE_ID) + "/sensor_data";
    
    FirebaseJson json;
    json.set("accel/x", accelX);
    json.set("accel/y", accelY);
    json.set("accel/z", accelZ);
    json.set("gyro/x", gyroX);
    json.set("gyro/y", gyroY);
    json.set("gyro/z", gyroZ);
    json.set("temperature", temperature);
    json.set("timestamp", millis());
    json.set("rssi", WiFi.RSSI());
    json.set("ip_address", WiFi.localIP().toString());
    
    // Add security signature
    String dataToSign = String(accelX) + String(accelY) + String(accelZ) + String(millis());
    json.set("signature", generateHMAC(dataToSign));
    
    if (Firebase.RTDB.setJSON(&fbdo, path.c_str(), &json)) {
      Serial.println("Sensor data published to Firebase");
    } else {
      Serial.println("Failed to publish sensor data: " + fbdo.errorReason());
      // Count errors for attack detection
      static int publishErrors = 0;
      publishErrors++;
      if (publishErrors > 3) {
        handleDetectedAttack("Data Disruption");
        publishErrors = 0;
      }
    }
  } else {
    if (!firebaseConnected && WiFi.status() == WL_CONNECTED) {
      Serial.println("Attempting Firebase reconnection...");
      initFirebase();
    }
  }
}

void handleFirebaseCommands() {
  if (Firebase.ready() && firebaseConnected) {
    String commandPath = "/devices/" + String(DEVICE_ID) + "/commands";
    
    if (Firebase.RTDB.getJSON(&fbdo, commandPath.c_str())) {
      FirebaseJson *json = fbdo.jsonObjectPtr();
      FirebaseJsonData result;
      
      // Get LED color
      if (json->get(result, "led_color")) {
        String colorStr = result.stringValue;
        if (colorStr.length() == 7 && colorStr[0] == '#') {
          long color = strtol(colorStr.substring(1).c_str(), NULL, 16);
          ledR = (color >> 16) & 0xFF;
          ledG = (color >> 8) & 0xFF;
          ledB = color & 0xFF;
          setRGBLED(ledR, ledG, ledB);
          Serial.println("LED color updated: " + colorStr);
        }
      }
      
      // Get display message
      if (json->get(result, "display_message")) {
        String newMessage = result.stringValue;
        displayMessage = newMessage;
        Serial.println("Display message updated: " + newMessage);
      }
      
    } else {
      Serial.println("Failed to get commands: " + fbdo.errorReason());
    }
  }
}

void updateOLEDDisplay() {
  display.clearDisplay();
  display.setCursor(0, 0);
  
  // Line 1: Device Status
  display.println("IoT Security Demo");
  
  // Line 2: WiFi Status
  display.print("WiFi: ");
  display.print(wifiStatus);
  display.print(" (");
  display.print(wifiStrength);
  display.println("dBm)");
  
  // Line 3: Firebase Status
  display.print("Firebase: ");
  display.println(firebaseConnected ? "Connected" : "Disconnected");
  
  // Line 4: Acceleration Data
  display.print("Accel: ");
  display.print(accelX, 1);
  display.print(",");
  display.print(accelY, 1);
  
  // Line 5: More sensor data
  display.setCursor(0, 32);
  display.print("Gyro: ");
  display.print(gyroX, 1);
  display.print(",");
  display.print(gyroY, 1);
  
  // Line 6: Temperature
  display.setCursor(0, 40);
  display.print("Temp: ");
  display.print(temperature, 1);
  display.print("C");
  
  // Line 7: Custom Message
  display.setCursor(0, 48);
  if (displayMessage.length() > 21) {
    String shortMessage = displayMessage.substring(0, 21);
    display.println(shortMessage);
  } else {
    display.println(displayMessage);
  }
  
  // Line 8: Security Status
  display.setCursor(0, 56);
  if (underAttack) {
    display.print("ATTACK: ");
    display.print(lastAttackType.substring(0, 10)); // Shorten if too long
  } else {
    display.print("Status: Secure");
  }
  
  display.display();
}

void setRGBLED(int r, int g, int b) {
  RgbColor color(r, g, b);
  led.SetPixelColor(0, color);
  led.Show();
}

void displaySecurityAlert(const String& alert) {
  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(0, 0);
  display.println("ALERT!");
  display.setTextSize(1);
  display.setCursor(0, 20);
  display.println("Attack Detected:");
  display.setCursor(0, 30);
  display.println(alert);
  display.setCursor(0, 45);
  display.println("Countermeasures...");
  display.display();
  delay(3000);
  display.setTextSize(1);
}

String generateHMAC(const String& data) {
  String result = "";
  const char* hmac_key = HMAC_KEY;
  
  for (int i = 0; i < data.length(); i++) {
    char c = data[i] ^ hmac_key[i % strlen(hmac_key)];
    result += String(c, HEX);
  }
  
  while (result.length() < 32) {
    result += "0";
  }
  return result.substring(0, 32);
}

bool verifyHMAC(const String& data, const String& receivedHMAC) {
  String calculatedHMAC = generateHMAC(data);
  return calculatedHMAC.equals(receivedHMAC);
}