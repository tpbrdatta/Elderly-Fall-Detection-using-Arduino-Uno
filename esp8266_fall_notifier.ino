#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>

// ======================================================
// WIFI
// ======================================================

const char* ssid = "Your_Wifi";
const char* password = "Wifi_password";

// ======================================================
// TELEGRAM
// ======================================================

const char* botToken = "YOUR_BOT_TOKEN_HERE";
const char* chatID = "YOUR_CHAT_ID_HERE";

// ======================================================
// WIFI SETTINGS
// ======================================================

const unsigned long WIFI_TIMEOUT = 15000;


// ======================================================
// DUPLICATE-COMMAND COOLDOWN
//
// The Uno now sends "FALL_DETECTED" up to 3 times per
// event (to survive occasional dropped bytes on the
// Uno->ESP link). This cooldown makes sure repeats within
// a few seconds don't trigger multiple Telegram messages.
// ======================================================

unsigned long lastAlertTime = 0;
const unsigned long ALERT_COOLDOWN = 8000;


// ======================================================
// URL ENCODING
// ======================================================

String urlEncode(const String& text) {

  String encoded;

  for (unsigned int i = 0; i < text.length(); i++) {

    char c = text.charAt(i);

    if (
      (c >= 'a' && c <= 'z') ||
      (c >= 'A' && c <= 'Z') ||
      (c >= '0' && c <= '9') ||
      c == '-' ||
      c == '_' ||
      c == '.' ||
      c == '~'
    ) {

      encoded += c;

    } else {

      encoded += '%';

      uint8_t value = (uint8_t)c;

      if (value < 16) {
        encoded += '0';
      }

      encoded += String(value, HEX);
    }
  }

  return encoded;
}


// ======================================================
// SEND TELEGRAM
// ======================================================

bool sendTelegram() {

  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }

  WiFiClientSecure client;

  client.setInsecure();
  client.setBufferSizes(512, 512);

  HTTPClient https;

  String message =
    "FALL DETECTED!\n"
    "Please check the elderly person immediately.";

  String url =
    "https://api.telegram.org/bot" +
    String(botToken) +
    "/sendMessage?chat_id=" +
    String(chatID) +
    "&text=" +
    urlEncode(message);

  if (!https.begin(client, url)) {
    return false;
  }

  Serial.print("Free heap before GET: ");
  Serial.println(ESP.getFreeHeap());

  https.setTimeout(10000);

  int httpCode = https.GET();

  Serial.print("HTTP code: ");
  Serial.println(httpCode);

  https.end();

  return (httpCode == HTTP_CODE_OK);
}


// ======================================================
// CONNECT WIFI
// ======================================================

bool connectWiFi() {

  if (WiFi.status() == WL_CONNECTED) {
    return true;
  }

  WiFi.mode(WIFI_STA);

  WiFi.begin(ssid, password);

  Serial.print("Free heap after WiFi.begin: ");
  Serial.println(ESP.getFreeHeap());

  unsigned long startTime = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - startTime < WIFI_TIMEOUT
  ) {

    delay(250);
  }

  return WiFi.status() == WL_CONNECTED;
}


// ======================================================
// SETUP
// ======================================================

void setup() {

  // ====================================================
  // SERIAL
  // ====================================================

  Serial.begin(9600);

  delay(500);

  Serial.println("BOOT_OK");


  // ====================================================
  // WIFI
  // ====================================================

  connectWiFi();


  // ====================================================
  // ESP READY
  // ====================================================

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("ESP_READY");

  } else {

    Serial.println("ESP_NOT_READY");
  }
}


// ======================================================
// LOOP
// ======================================================

void loop() {

  if (!Serial.available()) {
    return;
  }


  // ====================================================
  // RECEIVE COMMAND
  // ====================================================

  String command = Serial.readStringUntil('\n');

  command.trim();


  // ====================================================
  // FALL DETECTED
  // ====================================================

  if (command == "FALL_DETECTED") {

    // Ignore repeats that arrive within the cooldown
    // window (the Uno sends the command up to 3 times
    // per event for reliability).
    if (millis() - lastAlertTime < ALERT_COOLDOWN) {

      Serial.println("ALERT_SENT");
      return;
    }

    lastAlertTime = millis();


    // Make sure WiFi is available
    if (!connectWiFi()) {

      Serial.println("ALERT_FAILED");

      return;
    }


    // Send Telegram
    bool success = sendTelegram();


    // ==================================================
    // RETRY ONCE ON FAILURE
    // ==================================================

    if (!success) {

      Serial.println("ALERT_RETRY");

      delay(1000);

      success = sendTelegram();
    }


    // ==================================================
    // SEND RESPONSE TO UNO
    // ==================================================

    if (success) {

      Serial.println("ALERT_SENT");

    } else {

      Serial.println("ALERT_FAILED");
    }
  }
}
