#ifndef SECRETS_H
#define SECRETS_H

// WiFi Configuration
#define WIFI_SSID "Cyber"
#define WIFI_PASSWORD "12345678@"

// Firebase Configuration
#define FIREBASE_API_KEY "AIzaSyAD0tZkgq5aXQ8yyjwsoWbd4vpEPeelWdI"
#define FIREBASE_DATABASE_URL "https://smart-device-ff406-default-rtdb.firebaseio.com/"
#define FIREBASE_USER_EMAIL "techthinker01@gmail.com"
#define FIREBASE_USER_PASSWORD "12345678@"

// Device Configuration
#define DEVICE_ID "esp32s3_security_001"
// Proper 32-byte security key (256 bits)
#define SECURITY_KEY "4f7a32891cf5a6dbe9448276910d3ac8b25e9701fd28639b47ce851239d46fa0"
#define HMAC_KEY "MySecureHMACKeyForIoTDevice123!"

//Harddware Pins
#define I2C_SDA 8
#define I2C_SCL 9
#define RGB_LED_PIN 48

// Security Thresholds
#define DOS_PACKET_THRESHOLD 500  // packets per second
#define PACKET_CHECK_INTERVAL 1000
#define ATTACK_TIMEOUT 10000      // 10 seconds

#endif

