#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <WiFi.h>
#include <esp_now.h>

#define SERVOMIN  150
#define SERVOMAX  600
#define SERVO_FREQ 50

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver();

#define CH_BASE       0
#define CH_SHOULDER   1
#define CH_ARM        2
#define CH_WRIST_ROT  3
#define CH_WRIST      4
#define CH_GRIPPER    5
#define NUM_SERVOS    6

#define MODE_MANUAL 0
#define MODE_TRACK  1

int servoPos[NUM_SERVOS]   = {180, 0, 0, 140, 150, 60};
int targetPos[NUM_SERVOS]  = {180, 220, 290, 0, 0, 60};
int controlMode = MODE_MANUAL;

int mapAngle(int ch, int angle) {
  if (ch == CH_BASE || ch == CH_SHOULDER || ch == CH_ARM)
    return map(constrain(angle, 0, 360), 0, 360, SERVOMIN, SERVOMAX);
  else if (ch == CH_WRIST_ROT)
    return map(constrain(angle, 0, 140), 0, 140, SERVOMIN, SERVOMAX);
  else if (ch == CH_WRIST)
    return map(constrain(angle, 0, 150), 0, 150, SERVOMIN, SERVOMAX);
  else
    return map(constrain(angle, 0, 180), 0, 180, SERVOMIN, SERVOMAX);
}

int smooth(int current, int target, int step = 2) {
  if (current < target) return min(current + step, target);
  if (current > target) return max(current - step, target);
  return current;
}

// === ESP-NOW Receive Callback ===
void onReceiveData(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len) {
  if (controlMode != MODE_TRACK) return;
  if (len != NUM_SERVOS) return;

  for (int i = 0; i < NUM_SERVOS; i++) {
    targetPos[i] = incomingData[i];
  }

  Serial.print("ESP-NOW Received: ");
  for (int i = 0; i < NUM_SERVOS; i++) {
    Serial.print(targetPos[i]);
    Serial.print(i < NUM_SERVOS - 1 ? ", " : "\n");
  }
}

void printHelp() {
  Serial.println("\n=== ESP32 RoboArm Command Examples ===");
  Serial.println("To control servos in MANUAL mode:");
  Serial.println("  B180  -> Base to 180 deg (0–360)");
  Serial.println("  S90   -> Shoulder to 90 deg (0–360)");
  Serial.println("  A200  -> Arm to 200 deg (0–360)");
  Serial.println("  R70   -> Wrist rotation to 70 deg (0–140)");
  Serial.println("  W40   -> Wrist tilt to 40 deg (0–150)");
  Serial.println("  G30   -> Gripper to 30 deg (0–180)");
  Serial.println("");
  Serial.println("Special commands:");
  Serial.println("  HOME        -> Move to default pose");
  Serial.println("  POSE90      -> Allgl control");
  Serial.println("  MODE TRACK  -> Control via ESP-NOW (from controller)");
  Serial.println("=========================================\n");
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);  // SDA, SCL for ESP32
  pwm.begin();
  pwm.setPWMFreq(SERVO_FREQ);
  delay(10);

  for (int i = 0; i < NUM_SERVOS; i++) {
    pwm.setPWM(i, 0, mapAngle(i, servoPos[i]));
  }

  // === ESP-NOW Setup ===
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("❌ ESP-NOW initialization failed!");
    return;
  }
  esp_now_register_recv_cb(onReceiveData);

  Serial.println("✅ ESP32 RoboArm Ready.");
  printHelp();
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    cmd.toUpperCase();

    if (cmd.startsWith("MODE ")) {
      if (cmd.endsWith("TRACK")) {
        controlMode = MODE_TRACK;
        Serial.println("🔄 Switched to TRACK mode (ESP-NOW)");
      } else if (cmd.endsWith("MANUAL")) {
        controlMode = MODE_MANUAL;
        Serial.println("🖥️  Switched to MANUAL mode (Serial)");
      }
      return;
    }

    if (controlMode == MODE_MANUAL) {
      if (cmd == "POSE90") {
        for (int i = 0; i < NUM_SERVOS; i++) targetPos[i] = 90;
        Serial.println("🔁 All servos set to 90°");
        return;
      }

      if (cmd == "HOME") {
        targetPos[0] = 180;
        targetPos[1] = 220;
        targetPos[2] = 290;
        targetPos[3] = 0;
        targetPos[4] = 0;
        targetPos[5] = 60;
        Serial.println("🏠 Home pose activated");
        return;
      }

      if (cmd.length() < 2) return;
      char ch = cmd.charAt(0);
      int val = cmd.substring(1).toInt();

      int idx = -1;
      int maxAngle = 180;

      if (ch == 'B') { idx = CH_BASE; maxAngle = 360; }
      else if (ch == 'S') { idx = CH_SHOULDER; maxAngle = 360; }
      else if (ch == 'A') { idx = CH_ARM; maxAngle = 360; }
      else if (ch == 'R') { idx = CH_WRIST_ROT; maxAngle = 140; }
      else if (ch == 'W') { idx = CH_WRIST; maxAngle = 150; }
      else if (ch == 'G') { idx = CH_GRIPPER; maxAngle = 180; }

      if (idx >= 0 && val >= 0 && val <= maxAngle) {
        targetPos[idx] = val;
        Serial.printf("✅ Servo %c set to %d°\n", ch, val);
      } else {
        Serial.println("⚠️  Invalid command or angle out of range.");
      }
    }
  }

  for (int i = 0; i < NUM_SERVOS; i++) {
    servoPos[i] = smooth(servoPos[i], targetPos[i], 2);
    pwm.setPWM(i, 0, mapAngle(i, servoPos[i]));
  }

  delay(20); // 50Hz loop
}