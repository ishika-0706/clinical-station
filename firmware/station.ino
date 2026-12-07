#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

// ---------------- PIN CONFIGURATION ----------------
#define DHTPIN 2
#define DHTTYPE DHT11

#define BTN_MUTE_PIN 3      // Acknowledge / Mute Buzzer
#define BTN_MODE_PIN 4      // Cycle Local Patient Scenario (Standalone Mode)
#define PPG_LED_PIN 6       // Red LED for Fingertip Optical Pulse Sensor
#define BUZZER_PIN 8        // Active Piezo Buzzer
#define RGB_R_PIN 9         // RGB LED Red (PWM)
#define RGB_G_PIN 10        // RGB LED Green (PWM)
#define RGB_B_PIN 11        // RGB LED Blue (PWM)
#define PPG_SENSOR_PIN A0   // Photoresistor Voltage Divider

// Initialize I2C LCD (change 0x27 to 0x3F if text doesn't appear)
LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(DHTPIN, DHTTYPE);

// ---------------- CLINICAL STATE VARIABLES ----------------
float heartRate = 74.0;
float spo2 = 98.0;
float bodyTemp = 36.8;
float roomTemp = 25.0;
float roomHumidity = 50.0;

int news2Score = 0;
int maxSingleScore = 0;
String triageStatus = "NORMAL";

bool alarmMuted = false;
bool hilConnected = false;
int localScenario = 0; // 0: Normal, 1: Pyrexia (Fever), 2: Hypoxia, 3: Critical Sepsis

unsigned long lastTelemetryMs = 0;
unsigned long lastDhtMs = 0;
unsigned long lastBlinkMs = 0;
unsigned long lastButtonMs = 0;
bool alarmToggleState = false;

String serialBuffer = "";

// ---------------- HELPER FUNCTIONS ----------------
void setRGB(uint8_t r, uint8_t g, uint8_t b) {
  analogWrite(RGB_R_PIN, r);
  analogWrite(RGB_G_PIN, g);
  analogWrite(RGB_B_PIN, b);
}

int scoreSpO2(float val) {
  if (val <= 91.0) return 3;
  if (val <= 93.0) return 2;
  if (val <= 95.0) return 1;
  return 0;
}

int scoreHeartRate(float val) {
  if (val <= 40.0 || val >= 131.0) return 3;
  if (val >= 111.0) return 2;
  if ((val >= 41.0 && val <= 50.0) || (val >= 91.0 && val <= 110.0)) return 1;
  return 0;
}

int scoreTemp(float val) {
  if (val <= 35.0) return 3;
  if (val >= 39.1) return 2;
  if ((val >= 35.1 && val <= 36.0) || (val >= 38.1 && val <= 39.0)) return 1;
  return 0;
}

void evaluateNEWS2() {
  int s_o2 = scoreSpO2(spo2);
  int s_hr = scoreHeartRate(heartRate);
  int s_temp = scoreTemp(bodyTemp);

  news2Score = s_o2 + s_hr + s_temp;
  maxSingleScore = max(s_o2, max(s_hr, s_temp));

  if (news2Score >= 7) {
    triageStatus = "CRIT:EMERG";
  } else if (news2Score >= 5 || maxSingleScore == 3) {
    triageStatus = "ALERT:URG ";
  } else if (news2Score >= 1) {
    triageStatus = "MONITOR   ";
  } else {
    triageStatus = "NORMAL    ";
    alarmMuted = false; // Auto-reset mute once patient stabilizes
  }
}

void loadLocalScenario(int mode) {
  if (mode == 0) {
    heartRate = 74.0; spo2 = 98.5; bodyTemp = 36.8;
  } else if (mode == 1) {
    heartRate = 104.0; spo2 = 96.0; bodyTemp = 38.6; // Fever + Mild Tachycardia
  } else if (mode == 2) {
    heartRate = 112.0; spo2 = 90.0; bodyTemp = 37.0; // Acute Hypoxia
  } else {
    heartRate = 134.0; spo2 = 88.5; bodyTemp = 39.4; // Critical Decompensation
  }
}

void parseSerialPacket(String pkt) {
  // Expected format: <HR:78.5,SPO2:97.2,TEMP:37.1>
  int hrIdx = pkt.indexOf("HR:");
  int o2Idx = pkt.indexOf("SPO2:");
  int tpIdx = pkt.indexOf("TEMP:");

  if (hrIdx != -1 && o2Idx != -1 && tpIdx != -1) {
    int c1 = pkt.indexOf(',', hrIdx);
    int c2 = pkt.indexOf(',', o2Idx);
    int endIdx = pkt.indexOf('>', tpIdx);

    if (c1 != -1 && c2 != -1 && endIdx != -1) {
      heartRate = pkt.substring(hrIdx + 3, c1).toFloat();
      spo2 = pkt.substring(o2Idx + 5, c2).toFloat();
      bodyTemp = pkt.substring(tpIdx + 5, endIdx).toFloat();
      hilConnected = true;
    }
  }
}

void updateActuators() {
  unsigned long now = millis();

  if (news2Score == 0) {
    setRGB(0, 200, 0); // Solid Green
    digitalWrite(BUZZER_PIN, LOW);
  } else if (news2Score >= 1 && news2Score <= 4 && maxSingleScore < 3) {
    setRGB(255, 140, 0); // Solid Amber/Yellow
    digitalWrite(BUZZER_PIN, LOW);
  } else if (news2Score >= 5 && news2Score < 7 || (maxSingleScore == 3 && news2Score < 7)) {
    // Urgent: 1 Hz Flashing Red + Intermittent Beep
    if (now - lastBlinkMs >= 500) {
      lastBlinkMs = now;
      alarmToggleState = !alarmToggleState;
      setRGB(alarmToggleState ? 255 : 0, 0, 0);
      digitalWrite(BUZZER_PIN, (alarmToggleState && !alarmMuted) ? HIGH : LOW);
    }
  } else {
    // Emergency (>= 7): Rapid 4 Hz Red + Continuous Tone
    if (now - lastBlinkMs >= 125) {
      lastBlinkMs = now;
      alarmToggleState = !alarmToggleState;
      setRGB(alarmToggleState ? 255 : 0, 0, 0);
      digitalWrite(BUZZER_PIN, alarmMuted ? LOW : HIGH);
    }
  }
}

void updateDisplay() {
  lcd.setCursor(0, 0);
  lcd.print("HR:");
  lcd.print((int)round(heartRate));
  lcd.print(" O2:");
  lcd.print((int)round(spo2));
  lcd.print("%   ");

  lcd.setCursor(0, 1);
  lcd.print("T:");
  lcd.print(bodyTemp, 1);
  lcd.print(" ");
  lcd.print(triageStatus);
}

// ---------------- SETUP & MAIN LOOP ----------------
void setup() {
  Serial.begin(115200);

  pinMode(BTN_MUTE_PIN, INPUT_PULLUP);
  pinMode(BTN_MODE_PIN, INPUT_PULLUP);
  pinMode(PPG_LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RGB_R_PIN, OUTPUT);
  pinMode(RGB_G_PIN, OUTPUT);
  pinMode(RGB_B_PIN, OUTPUT);

  digitalWrite(PPG_LED_PIN, HIGH); // Turn on Red LED for fingertip optical sensor
  digitalWrite(BUZZER_PIN, LOW);

  dht.begin();
  lcd.init();
  lcd.backlight();

  // Hardware Self-Test Splash
  lcd.setCursor(0, 0);
  lcd.print("CLINICAL TRIAGE ");
  lcd.setCursor(0, 1);
  lcd.print("HIL SYSTEM INIT ");
  setRGB(0, 0, 255);
  delay(800);
  setRGB(0, 200, 0);
  lcd.clear();
}

void loop() {
  unsigned long now = millis();

  // 1. Read incoming Python HIL packets
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();
    if (ch == '<') {
      serialBuffer = "<";
    } else if (serialBuffer.length() > 0) {
      serialBuffer += ch;
      if (ch == '>') {
        parseSerialPacket(serialBuffer);
        serialBuffer = "";
      }
    }
  }

  // 2. Check Physical Push Buttons (with 250 ms debounce)
  if (now - lastButtonMs > 250) {
    if (digitalRead(BTN_MUTE_PIN) == LOW) {
      alarmMuted = !alarmMuted;
      lastButtonMs = now;
    }
    if (digitalRead(BTN_MODE_PIN) == LOW) {
      hilConnected = false; // Switch to manual local scenario cycling
      localScenario = (localScenario + 1) % 4;
      loadLocalScenario(localScenario);
      lastButtonMs = now;
    }
  }

  // 3. Read Physical DHT11 Ward Conditions every 2 seconds
  if (now - lastDhtMs >= 2000) {
    lastDhtMs = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      roomTemp = t;
      roomHumidity = h;
    }
  }

  // 4. Evaluate NEWS2 Clinical Triage & Drive LED/Buzzer
  evaluateNEWS2();
  updateActuators();

  // 5. Stream Live Telemetry & Refresh LCD at 20 Hz (every 50 ms)
  if (now - lastTelemetryMs >= 50) {
    lastTelemetryMs = now;
    int rawPPG = analogRead(PPG_SENSOR_PIN);

    updateDisplay();

    // CSV Telemetry Frame sent to Python:
    // PPG_Raw,RoomTemp_C,RoomHum_Pct,NEWS2_Score,Muted
    Serial.print(rawPPG);
    Serial.print(",");
    Serial.print(roomTemp, 1);
    Serial.print(",");
    Serial.print(roomHumidity, 1);
    Serial.print(",");
    Serial.print(news2Score);
    Serial.print(",");
    Serial.println(alarmMuted ? 1 : 0);
  }
}