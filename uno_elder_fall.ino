#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SoftwareSerial.h>
#include <math.h>

// ======================================================
// PIN CONFIGURATION
// ======================================================

#define MPU_ADDR 0x68

#define PULSE_PIN        A0
#define PULSE_BUTTON_PIN 6
#define CANCEL_BUTTON_PIN 7
#define BUZZER_PIN 8

#define GREEN_LED_PIN 9
#define RED_LED_PIN   10

// ESP8266 communication
#define ESP_RX_PIN 2
#define ESP_TX_PIN 3


// ======================================================
// LCD
// ======================================================

LiquidCrystal_I2C lcd(0x27, 16, 2);


// ======================================================
// ESP8266 SERIAL
// ======================================================

SoftwareSerial espSerial(ESP_RX_PIN, ESP_TX_PIN);


// ======================================================
// MPU6050 REGISTERS
// ======================================================

#define PWR_MGMT_1   0x6B
#define GYRO_CONFIG  0x1B
#define ACCEL_CONFIG 0x1C
#define ACCEL_XOUT_H 0x3B


// ======================================================
// ACCELEROMETER CALIBRATION
// DO NOT CHANGE
// ======================================================

const float AX_OFFSET = 247.5;
const float AY_OFFSET = 58.0;
const float AZ_OFFSET = 1645.5;

const float AX_SCALE = 16367.5;
const float AY_SCALE = 16354.0;
const float AZ_SCALE = 16571.5;


// ======================================================
// GYROSCOPE CALIBRATION
// DO NOT CHANGE
// ======================================================

const float GYRO_X_BIAS = -109.79;
const float GYRO_Y_BIAS = 6.31;
const float GYRO_Z_BIAS = 53.34;

const float GYRO_SENSITIVITY = 65.5;


// ======================================================
// FALL DETECTION THRESHOLDS
// DO NOT CHANGE
// ======================================================

const float FREE_FALL_THRESHOLD = 0.50;
const float IMPACT_THRESHOLD     = 2.50;
const float ROTATION_THRESHOLD   = 150.0;


// ======================================================
// FALL DETECTION TIMING
// DO NOT CHANGE
// ======================================================

const int FREE_FALL_SAMPLES = 2;

const unsigned long FALL_WINDOW = 500;
const unsigned long CANDIDATE_TIME = 2000;


// ======================================================
// FALL STATES
// ======================================================

enum FallState {
  NORMAL,
  POSSIBLE_EVENT,
  FALL_CANDIDATE,
  SUSPECTED_FALL
};

FallState state = NORMAL;


// ======================================================
// FALL VARIABLES
// ======================================================

int freeFallCount = 0;

bool impactDetected = false;
bool rotationDetected = false;

unsigned long possibleEventTime = 0;
unsigned long candidateStartTime = 0;


// ======================================================
// ALARM
// ======================================================

bool alarmActive = false;

unsigned long alarmStartTime = 0;
unsigned long lastAlarmBeep = 0;

const unsigned long ALARM_DURATION = 10000;
const unsigned long BEEP_INTERVAL = 500;

bool buzzerState = false;


// ======================================================
// PULSE MONITOR
// ======================================================

bool pulseMonitoring = false;

bool lastPulseButtonReading = HIGH;
bool pulseButtonState = HIGH;

unsigned long pulseDebounceTime = 0;


// ======================================================
// CANCEL BUTTON
// ======================================================

bool lastCancelButtonReading = HIGH;
bool cancelButtonState = HIGH;

unsigned long cancelDebounceTime = 0;


// ======================================================
// PULSE BPM
// ======================================================

float bpm = 0;

unsigned long lastBeatTime = 0;

const int PULSE_THRESHOLD = 550;

bool pulseAboveThreshold = false;


// ======================================================
// PULSE TIMING
// ======================================================

unsigned long lastPulseSample = 0;
unsigned long lastPulsePrint = 0;

const unsigned long PULSE_SAMPLE_INTERVAL = 20;
const unsigned long PULSE_PRINT_INTERVAL = 200;


// ======================================================
// LCD TIMING
// ======================================================

unsigned long lastLCDUpdate = 0;

const unsigned long LCD_UPDATE_INTERVAL = 250;


// ======================================================
// LCD MEMORY
// ======================================================

FallState lastDisplayedState = NORMAL;
bool lastDisplayedPulseMode = false;
int lastDisplayedBPM = -1;


// ======================================================
// WRITE MPU REGISTER
// ======================================================

void writeRegister(byte reg, byte value) {

  Wire.beginTransmission(MPU_ADDR);

  Wire.write(reg);
  Wire.write(value);

  Wire.endTransmission();
}


// ======================================================
// READ MPU6050
// ======================================================

bool readMPU(
  int16_t &ax,
  int16_t &ay,
  int16_t &az,
  int16_t &gx,
  int16_t &gy,
  int16_t &gz
) {

  Wire.beginTransmission(MPU_ADDR);

  Wire.write(ACCEL_XOUT_H);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  Wire.requestFrom(MPU_ADDR, 14);

  if (Wire.available() < 14) {
    return false;
  }

  ax = (Wire.read() << 8) | Wire.read();
  ay = (Wire.read() << 8) | Wire.read();
  az = (Wire.read() << 8) | Wire.read();

  // Skip temperature
  Wire.read();
  Wire.read();

  gx = (Wire.read() << 8) | Wire.read();
  gy = (Wire.read() << 8) | Wire.read();
  gz = (Wire.read() << 8) | Wire.read();

  return true;
}


// ======================================================
// PRINT STATE NAME
// ======================================================

void printStateName() {

  switch (state) {

    case NORMAL:
      Serial.print(F("NORMAL"));
      break;

    case POSSIBLE_EVENT:
      Serial.print(F("POSSIBLE_EVENT"));
      break;

    case FALL_CANDIDATE:
      Serial.print(F("FALL_CANDIDATE"));
      break;

    case SUSPECTED_FALL:
      Serial.print(F("SUSPECTED_FALL"));
      break;

    default:
      Serial.print(F("UNKNOWN"));
      break;
  }
}


// ======================================================
// LCD PRINT HELPER
// ======================================================

void printLine(byte row, const __FlashStringHelper* text) {

  lcd.setCursor(0, row);

  lcd.print(F("                "));

  lcd.setCursor(0, row);

  lcd.print(text);
}


// ======================================================
// LCD BPM LINE
// ======================================================

void printBPMLine() {

  lcd.setCursor(0, 1);

  lcd.print(F("                "));

  lcd.setCursor(0, 1);

  lcd.print(F("BPM: "));

  if (bpm > 0) {
    lcd.print((int)round(bpm));
  }
  else {
    lcd.print(F("--"));
  }
}


// ======================================================
// LCD UPDATE
//
// IMPORTANT:
// Fall state remains the main LCD information.
// BPM is displayed ONLY when pulseMonitoring == true.
// ======================================================

void updateLCD() {

  unsigned long now = millis();

  if (now - lastLCDUpdate < LCD_UPDATE_INTERVAL) {
    return;
  }

  lastLCDUpdate = now;


  // ====================================================
  // ALARM
  // ====================================================

  if (alarmActive) {

    lcd.clear();

    printLine(0, F("!!! FALL ALERT !!!"));

    if (pulseMonitoring) {
      printBPMLine();
    }
    else {
      lcd.setCursor(0, 1);
      lcd.print(F("CANCEL: "));

      int remaining =
        10 - ((now - alarmStartTime) / 1000);

      if (remaining < 0) {
        remaining = 0;
      }

      lcd.print(remaining);
      lcd.print(F("s"));
    }

    return;
  }


  // ====================================================
  // SUSPECTED FALL
  // ====================================================

  if (state == SUSPECTED_FALL) {

    if (
      lastDisplayedState != SUSPECTED_FALL ||
      lastDisplayedPulseMode != pulseMonitoring ||
      lastDisplayedBPM != (int)round(bpm)
    ) {

      lcd.clear();

      printLine(0, F("!!! FALL ALERT !!!"));

      if (pulseMonitoring) {
        printBPMLine();
      }
      else {
        printLine(1, F("PRESS D7"));
      }

      lastDisplayedState = SUSPECTED_FALL;
      lastDisplayedPulseMode = pulseMonitoring;
      lastDisplayedBPM = (int)round(bpm);
    }

    return;
  }


  // ====================================================
  // POSSIBLE FALL
  // ====================================================

  if (state == POSSIBLE_EVENT) {

    if (
      lastDisplayedState != POSSIBLE_EVENT ||
      lastDisplayedPulseMode != pulseMonitoring ||
      lastDisplayedBPM != (int)round(bpm)
    ) {

      lcd.clear();

      if (pulseMonitoring) {

        printLine(0, F("POSSIBLE FALL"));

        printBPMLine();
      }

      else {

        printLine(0, F("WARNING!"));
        printLine(1, F("CHECKING FALL"));
      }

      lastDisplayedState = POSSIBLE_EVENT;
      lastDisplayedPulseMode = pulseMonitoring;
      lastDisplayedBPM = (int)round(bpm);
    }

    return;
  }


  // ====================================================
  // FALL CANDIDATE
  // ====================================================

  if (state == FALL_CANDIDATE) {

    if (
      lastDisplayedState != FALL_CANDIDATE ||
      lastDisplayedPulseMode != pulseMonitoring ||
      lastDisplayedBPM != (int)round(bpm)
    ) {

      lcd.clear();

      if (pulseMonitoring) {

        printLine(0, F("FALL CANDIDATE"));

        printBPMLine();
      }

      else {

        printLine(0, F("FALL CANDIDATE"));
        printLine(1, F("PLEASE WAIT..."));
      }

      lastDisplayedState = FALL_CANDIDATE;
      lastDisplayedPulseMode = pulseMonitoring;
      lastDisplayedBPM = (int)round(bpm);
    }

    return;
  }


  // ====================================================
  // NORMAL + PULSE OFF
  // ====================================================

  if (!pulseMonitoring) {

    if (
      lastDisplayedState != NORMAL ||
      lastDisplayedPulseMode
    ) {

      lcd.clear();

      printLine(0, F("ELDER FALL"));
      printLine(1, F("STATUS: NORMAL"));

      lastDisplayedState = NORMAL;
      lastDisplayedPulseMode = false;
      lastDisplayedBPM = -1;
    }

    return;
  }


  // ====================================================
  // NORMAL + PULSE ON
  // ====================================================

  if (
    lastDisplayedState != NORMAL ||
    !lastDisplayedPulseMode ||
    lastDisplayedBPM != (int)round(bpm)
  ) {

    lcd.clear();

    printLine(0, F("STATUS: NORMAL"));

    printBPMLine();

    lastDisplayedState = NORMAL;
    lastDisplayedPulseMode = true;
    lastDisplayedBPM = (int)round(bpm);
  }
}


// ======================================================
// START ALARM
// ======================================================

void startAlarm() {

  alarmActive = true;

  alarmStartTime = millis();

  lastAlarmBeep = millis();

  buzzerState = true;

  tone(BUZZER_PIN, 10);

  Serial.println();

  Serial.println(F("================================"));
  Serial.println(F("       !!! FALL ALERT !!!"));
  Serial.println(F("================================"));
  Serial.println(F("SUSPECTED FALL DETECTED"));
  Serial.println(F("10 SECOND CANCEL WINDOW"));
  Serial.println(F("Press D7 to cancel."));
  Serial.println();
}


// ======================================================
// STOP ALARM
// ======================================================

void stopAlarm() {

  noTone(BUZZER_PIN);

  buzzerState = false;

  alarmActive = false;

  Serial.println();

  Serial.println(F("================================"));
  Serial.println(F("       ALARM CANCELLED"));
  Serial.println(F("================================"));
  Serial.println(F("NO NOTIFICATION SENT"));
  Serial.println();


  state = NORMAL;

  freeFallCount = 0;

  impactDetected = false;

  rotationDetected = false;

  possibleEventTime = 0;

  candidateStartTime = 0;

  // Reset pulse monitoring back off after an event resolves
  pulseMonitoring = false;
  bpm = 0;
  lastBeatTime = 0;
  pulseAboveThreshold = false;

  lastDisplayedState = FALL_CANDIDATE;
  lastDisplayedPulseMode = true; // force LCD refresh back to NORMAL screen
  lastDisplayedBPM = -1;
}


// ======================================================
// SEND FALL COMMAND TO ESP8266
//
// FIX: A short delay lets the I2C bus settle before we
// bit-bang SoftwareSerial (I2C transactions can disrupt
// SoftwareSerial timing if they happen back-to-back).
// We also send the command 3 times with spacing so a
// single dropped/corrupted transmission doesn't sink the
// whole alert. The ESP has a cooldown to avoid triggering
// 3 separate Telegram messages from the repeats.
// ======================================================

void sendFallNotification() {

  Serial.println();

  Serial.println(F("================================"));
  Serial.println(F("[ESP8266] Sending FALL_DETECTED"));
  Serial.println(F("================================"));

  delay(50); // let I2C bus settle before SoftwareSerial writes

  for (int i = 0; i < 3; i++) {
    espSerial.println(F("FALL_DETECTED"));
    delay(150);
  }

  Serial.println(F("[ESP8266] Command transmitted"));
  Serial.println(F("[ESP8266] Waiting for confirmation..."));
  Serial.println();
}


// ======================================================
// HANDLE ALARM
// ======================================================

void handleAlarm() {

  unsigned long now = millis();


  // ====================================================
  // CANCEL BUTTON
  // ====================================================

  if (digitalRead(CANCEL_BUTTON_PIN) == LOW) {

    delay(30);

    if (digitalRead(CANCEL_BUTTON_PIN) == LOW) {

      stopAlarm();

      return;
    }
  }


  // ====================================================
  // BEEP-BEEP
  // ====================================================

  if (now - lastAlarmBeep >= BEEP_INTERVAL) {

    lastAlarmBeep = now;

    buzzerState = !buzzerState;

    if (buzzerState) {

      tone(BUZZER_PIN, 10);

      Serial.println(F("[ALARM] BEEP"));
    }

    else {

      noTone(BUZZER_PIN);

      Serial.println(F("[ALARM] SILENCE"));
    }
  }


  // ====================================================
  // 10 SECOND TIMER
  // ====================================================

  if (now - alarmStartTime >= ALARM_DURATION) {

    noTone(BUZZER_PIN);

    buzzerState = false;

    alarmActive = false;


    Serial.println();

    Serial.println(F("================================"));
    Serial.println(F("[ALARM] 10 SECONDS EXPIRED"));
    Serial.println(F("[ALARM] NO CANCELLATION"));
    Serial.println(F("================================"));


    lcd.clear();

    printLine(0, F("NO RESPONSE"));
    printLine(1, F("SENDING ALERT"));


    sendFallNotification();


    // ==================================================
    // WAIT FOR ESP CONFIRMATION
    // ==================================================

    // Flush any stale bytes sitting in the buffer before
    // we start listening for this round's response.
    while (espSerial.available()) {
      espSerial.read();
    }

    unsigned long waitStart = millis();

    bool alertConfirmed = false;

    char responseBuf[20];

    byte bufIndex = 0;

    // Widened from 5000 -> 15000 to comfortably cover the
    // ESP's own HTTPS timeout (10s) plus one retry attempt.
    while (millis() - waitStart < 15000) {

      if (espSerial.available()) {

        char c = espSerial.read();

        // Diagnostic: prints every raw byte received from the
        // ESP so we can see if bytes are arriving at all, even
        // if they don't form a clean matched line. Safe to
        // remove once communication is confirmed reliable.
        Serial.print(F("[RAW] "));
        Serial.println((int)c);

        if (c == '\n' || c == '\r') {

          if (bufIndex > 0) {

            responseBuf[bufIndex] = '\0';


            Serial.print(F("[ESP8266] "));

            Serial.println(responseBuf);


            if (
              strcmp(
                responseBuf,
                "ALERT_SENT"
              ) == 0
            ) {

              alertConfirmed = true;

              break;
            }


            if (
              strcmp(
                responseBuf,
                "ALERT_FAILED"
              ) == 0
            ) {

              break;
            }


            bufIndex = 0;
          }
        }

        else if (
          bufIndex <
          sizeof(responseBuf) - 1
        ) {

          responseBuf[bufIndex++] = c;
        }
      }
    }


    // ==================================================
    // RESULT
    // ==================================================

    lcd.clear();


    if (alertConfirmed) {

      printLine(0, F("ALERT SENT"));

      if (pulseMonitoring) {
        printBPMLine();
      }
      else {
        printLine(1, F("HELP NOTIFIED"));
      }


      Serial.println();

      Serial.println(F("================================"));
      Serial.println(F("[TELEGRAM] ALERT CONFIRMED"));
      Serial.println(F("[SYSTEM] HELP NOTIFIED"));
      Serial.println(F("================================"));
      Serial.println();
    }

    else {

      printLine(0, F("ALERT FAILED"));

      printLine(1, F("CHECK WIFI"));


      Serial.println();

      Serial.println(F("================================"));
      Serial.println(F("[WARNING] ALERT NOT CONFIRMED"));
      Serial.println(F("[WARNING] CHECK ESP8266/WIFI"));
      Serial.println(F("================================"));
      Serial.println();
    }


    delay(2000);


    // ==================================================
    // RETURN TO NORMAL
    // ==================================================

    state = NORMAL;

    freeFallCount = 0;

    impactDetected = false;

    rotationDetected = false;

    possibleEventTime = 0;

    candidateStartTime = 0;

    // Reset pulse monitoring back off after an event resolves
    pulseMonitoring = false;
    bpm = 0;
    lastBeatTime = 0;
    pulseAboveThreshold = false;

    lastDisplayedState = FALL_CANDIDATE;
    lastDisplayedPulseMode = true; // force LCD refresh back to NORMAL screen
    lastDisplayedBPM = -1;

    updateLCD();
  }
}


// ======================================================
// HANDLE CANCEL BUTTON
// ======================================================

void handleCancelButton() {

  bool reading =
    digitalRead(CANCEL_BUTTON_PIN);


  if (reading != lastCancelButtonReading) {

    cancelDebounceTime = millis();
  }


  if (
    millis() - cancelDebounceTime >
    50
  ) {

    if (reading != cancelButtonState) {

      cancelButtonState = reading;


      if (cancelButtonState == LOW) {

        if (alarmActive) {

          stopAlarm();
        }
      }
    }
  }


  lastCancelButtonReading = reading;
}


// ======================================================
// HANDLE PULSE BUTTON
// ======================================================

void handlePulseButton() {

  bool reading =
    digitalRead(PULSE_BUTTON_PIN);


  if (reading != lastPulseButtonReading) {

    pulseDebounceTime = millis();
  }


  if (
    millis() - pulseDebounceTime >
    50
  ) {

    if (reading != pulseButtonState) {

      pulseButtonState = reading;


      if (pulseButtonState == LOW) {

        pulseMonitoring =
          !pulseMonitoring;


        if (pulseMonitoring) {

          Serial.println();
          Serial.println(F("================================"));
          Serial.println(F("       PULSE MONITOR: ON"));
          Serial.println(F("================================"));
          Serial.println(F("Place finger on pulse sensor."));
          Serial.println();


          bpm = 0;

          lastBeatTime = 0;

          pulseAboveThreshold = false;

          lastPulseSample = millis();

          lastPulsePrint = millis();


          // Force LCD refresh
          lastDisplayedPulseMode = false;
        }

        else {

          Serial.println();
          Serial.println(F("================================"));
          Serial.println(F("       PULSE MONITOR: OFF"));
          Serial.println(F("================================"));
          Serial.println();


          bpm = 0;

          lastBeatTime = 0;

          pulseAboveThreshold = false;


          // Force LCD back to fall-state display
          lastDisplayedPulseMode = true;
        }
      }
    }
  }


  lastPulseButtonReading = reading;
}


// ======================================================
// HANDLE PULSE SENSOR
// ======================================================

void handlePulseSensor() {

  if (!pulseMonitoring) {
    return;
  }


  unsigned long now = millis();


  if (
    now - lastPulseSample <
    PULSE_SAMPLE_INTERVAL
  ) {

    return;
  }


  lastPulseSample = now;


  int pulseRaw =
    analogRead(PULSE_PIN);


  bool aboveThreshold =
    pulseRaw > PULSE_THRESHOLD;


  // ====================================================
  // RISING EDGE
  // ====================================================

  if (
    aboveThreshold &&
    !pulseAboveThreshold
  ) {

    if (lastBeatTime != 0) {

      unsigned long interval =
        now - lastBeatTime;


      if (
        interval >= 400 &&
        interval <= 1500
      ) {

        bpm =
          60000.0 / interval;
      }
    }


    lastBeatTime = now;
  }


  pulseAboveThreshold =
    aboveThreshold;


  // ====================================================
  // SERIAL PULSE DATA
  // ====================================================

  if (
    now - lastPulsePrint >=
    PULSE_PRINT_INTERVAL
  ) {

    lastPulsePrint = now;


    Serial.print(F("Pulse Raw: "));

    Serial.print(pulseRaw);

    Serial.print(F("    BPM: "));


    if (bpm > 0) {

      Serial.println(bpm, 1);
    }

    else {

      Serial.println(F("--"));
    }
  }
}


// ======================================================
// LED CONTROL
// ======================================================

void updateLEDs() {

  switch (state) {

    case NORMAL:

      digitalWrite(GREEN_LED_PIN, HIGH);
      digitalWrite(RED_LED_PIN, LOW);

      break;


    case POSSIBLE_EVENT:

      digitalWrite(GREEN_LED_PIN, LOW);
      digitalWrite(RED_LED_PIN, LOW);

      break;


    case FALL_CANDIDATE:

      digitalWrite(GREEN_LED_PIN, LOW);
      digitalWrite(RED_LED_PIN, LOW);

      break;


    case SUSPECTED_FALL:

      digitalWrite(GREEN_LED_PIN, LOW);
      digitalWrite(RED_LED_PIN, HIGH);

      break;
  }
}


// ======================================================
// SETUP
// ======================================================

void setup() {

  Serial.begin(115200);

  espSerial.begin(9600);


  // ====================================================
  // PINS
  // ====================================================

  pinMode(BUZZER_PIN, OUTPUT);

  pinMode(CANCEL_BUTTON_PIN, INPUT_PULLUP);

  pinMode(PULSE_BUTTON_PIN, INPUT_PULLUP);

  pinMode(PULSE_PIN, INPUT);

  pinMode(GREEN_LED_PIN, OUTPUT);

  pinMode(RED_LED_PIN, OUTPUT);


  digitalWrite(GREEN_LED_PIN, HIGH);
  digitalWrite(RED_LED_PIN, LOW);

  noTone(BUZZER_PIN);


  // ====================================================
  // I2C
  // ====================================================

  Wire.begin();

  delay(500);


  // ====================================================
  // LCD
  // ====================================================

  lcd.init();

  lcd.backlight();

  lcd.clear();

  printLine(0, F("ELDER FALL"));

  printLine(1, F("INITIALIZING..."));

  delay(1000);


  // ====================================================
  // MPU6050
  // ====================================================

  writeRegister(PWR_MGMT_1, 0x00);

  delay(100);


  // +/-2g
  writeRegister(ACCEL_CONFIG, 0x00);


  // +/-500 deg/s
  writeRegister(GYRO_CONFIG, 0x08);

  delay(100);


  // ====================================================
  // SERIAL STARTUP
  // ====================================================

  Serial.println();

  Serial.println(F("=============================================="));
  Serial.println(F("       ELDER FALL DETECTION SYSTEM"));
  Serial.println(F("=============================================="));

  Serial.println();

  Serial.println(F("MPU6050 initialized."));
  Serial.println(F("LCD initialized at 0x27."));
  Serial.println(F("Accelerometer: +/-2g"));
  Serial.println(F("Gyroscope: +/-500 deg/s"));

  Serial.println();

  Serial.println(F("Fall thresholds:"));
  Serial.println(F("Free Fall   < 0.50 g"));
  Serial.println(F("Impact      > 2.50 g"));
  Serial.println(F("Rotation    > 150 deg/s"));

  Serial.println();

  Serial.println(F("Pins:"));
  Serial.println(F("MPU6050 SDA      A4"));
  Serial.println(F("MPU6050 SCL      A5"));
  Serial.println(F("LCD SDA          A4"));
  Serial.println(F("LCD SCL          A5"));
  Serial.println(F("Pulse Sensor     A0"));
  Serial.println(F("Pulse Button     D6"));
  Serial.println(F("Cancel Button    D7"));
  Serial.println(F("Buzzer           D8"));
  Serial.println(F("Green LED        D9"));
  Serial.println(F("Red LED          D10"));
  Serial.println(F("ESP8266 RX       D2"));
  Serial.println(F("ESP8266 TX       D3"));

  Serial.println();

  Serial.println(F("ESP8266 serial link initialized."));

  Serial.println();

  Serial.println(F("System ready."));

  Serial.println();


  // ====================================================
  // NORMAL LCD
  // ====================================================

  lcd.clear();

  printLine(0, F("ELDER FALL"));

  printLine(1, F("STATUS: NORMAL"));

  lastDisplayedState = NORMAL;

  lastDisplayedPulseMode = false;

  lastDisplayedBPM = -1;
}


// ======================================================
// MAIN LOOP
// ======================================================

void loop() {

  // ====================================================
  // BUTTONS
  // ====================================================

  handleCancelButton();

  handlePulseButton();


  // ====================================================
  // ALARM HAS PRIORITY
  // ====================================================

  if (alarmActive) {

    handleAlarm();

    updateLEDs();

    updateLCD();

    return;
  }


  // ====================================================
  // PULSE
  // ====================================================

  handlePulseSensor();


  // ====================================================
  // MPU6050
  // ====================================================

  int16_t rawAx;
  int16_t rawAy;
  int16_t rawAz;

  int16_t rawGx;
  int16_t rawGy;
  int16_t rawGz;


  if (
    !readMPU(
      rawAx,
      rawAy,
      rawAz,
      rawGx,
      rawGy,
      rawGz
    )
  ) {

    Serial.println(
      F("ERROR: MPU6050 read failed")
    );

    delay(100);

    return;
  }


  // ====================================================
  // ACCELEROMETER CALIBRATION
  // EXACT SAME VALUES
  // ====================================================

  float ax =
    (rawAx - AX_OFFSET) /
    AX_SCALE;

  float ay =
    (rawAy - AY_OFFSET) /
    AY_SCALE;

  float az =
    (rawAz - AZ_OFFSET) /
    AZ_SCALE;


  // ====================================================
  // GYROSCOPE CALIBRATION
  // EXACT SAME VALUES
  // ====================================================

  float gx =
    (rawGx - GYRO_X_BIAS) /
    GYRO_SENSITIVITY;

  float gy =
    (rawGy - GYRO_Y_BIAS) /
    GYRO_SENSITIVITY;

  float gz =
    (rawGz - GYRO_Z_BIAS) /
    GYRO_SENSITIVITY;


  // ====================================================
  // MAGNITUDES
  // ====================================================

  float accelMagnitude =
    sqrt(
      ax * ax +
      ay * ay +
      az * az
    );


  float gyroMagnitude =
    sqrt(
      gx * gx +
      gy * gy +
      gz * gz
    );


  unsigned long now = millis();


  // ====================================================
  // CONDITIONS
  // ====================================================

  bool freeFall =
    accelMagnitude <
    FREE_FALL_THRESHOLD;


  bool impact =
    accelMagnitude >
    IMPACT_THRESHOLD;


  bool rapidRotation =
    gyroMagnitude >
    ROTATION_THRESHOLD;


  // ====================================================
  // FALL STATE MACHINE
  // SAME LOGIC AS YOUR WORKING VERSION
  // ====================================================

  switch (state) {

    // ==================================================
    // NORMAL
    // ==================================================

    case NORMAL:

      if (freeFall) {

        freeFallCount++;
      }

      else {

        freeFallCount = 0;
      }


      if (
        freeFallCount >=
        FREE_FALL_SAMPLES
      ) {

        state = POSSIBLE_EVENT;

        possibleEventTime = now;

        impactDetected = false;

        rotationDetected = false;

        freeFallCount = 0;


        Serial.println();

        Serial.println(F("================================"));
        Serial.println(F("POSSIBLE FALL EVENT"));
        Serial.println(F("================================"));

        Serial.print(F("Acceleration: "));
        Serial.print(accelMagnitude, 3);
        Serial.println(F(" g"));

        Serial.print(F("Gyro: "));
        Serial.print(gyroMagnitude, 1);
        Serial.println(F(" deg/s"));

        Serial.println();
      }

      break;


    // ==================================================
    // POSSIBLE EVENT
    // ==================================================

    case POSSIBLE_EVENT:

      if (impact) {

        impactDetected = true;

        Serial.println(
          F("[FALL] Impact detected")
        );
      }


      if (rapidRotation) {

        rotationDetected = true;

        Serial.println(
          F("[FALL] Rapid rotation detected")
        );
      }


      if (
        impactDetected &&
        rotationDetected
      ) {

        state = FALL_CANDIDATE;

        candidateStartTime = now;


        Serial.println();

        Serial.println(F("================================"));
        Serial.println(F("FALL CANDIDATE"));
        Serial.println(F("================================"));

        Serial.println();
      }


      else if (
        now - possibleEventTime >
        FALL_WINDOW
      ) {

        state = NORMAL;

        impactDetected = false;

        rotationDetected = false;


        Serial.println(
          F("[FALL] Possible event expired")
        );

        Serial.println(
          F("[FALL] Returning to NORMAL")
        );
      }

      break;


    // ==================================================
    // FALL CANDIDATE
    // ==================================================

    case FALL_CANDIDATE:

      if (
        now - candidateStartTime >=
        CANDIDATE_TIME
      ) {

        state = SUSPECTED_FALL;


        Serial.println();

        Serial.println(F("================================"));
        Serial.println(F("SUSPECTED FALL"));
        Serial.println(F("================================"));

        Serial.println();


        if (!alarmActive) {

          startAlarm();
        }
      }

      break;


    // ==================================================
    // SUSPECTED FALL
    // ==================================================

    case SUSPECTED_FALL:

      break;
  }


  // ====================================================
  // UPDATE LED
  // ====================================================

  updateLEDs();


  // ====================================================
  // UPDATE LCD
  // ====================================================

  updateLCD();


  // ====================================================
  // SERIAL DATA LOG
  // ====================================================

  Serial.print(F("MPU,"));

  Serial.print(now);

  Serial.print(F(","));

  Serial.print(ax, 3);

  Serial.print(F(","));

  Serial.print(ay, 3);

  Serial.print(F(","));

  Serial.print(az, 3);

  Serial.print(F(","));

  Serial.print(accelMagnitude, 3);

  Serial.print(F(","));

  Serial.print(gx, 1);

  Serial.print(F(","));

  Serial.print(gy, 1);

  Serial.print(F(","));

  Serial.print(gz, 1);

  Serial.print(F(","));

  Serial.print(gyroMagnitude, 1);

  Serial.print(F(","));

  printStateName();

  Serial.println();


  // ====================================================
  // SAMPLING
  // SAME AS PREVIOUS CODE
  // ====================================================

  delay(50);
}
