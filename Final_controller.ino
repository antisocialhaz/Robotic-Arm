#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <esp_now.h>
#include <WiFi.h>

// OLED config
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// I2C pins for ESP32-C3
#define I2C_SDA 9
#define I2C_SCL 8

// Joystick and buttons
#define J1_X 0   // Right joystick X - Wrist Rot
#define J1_Y 1   // Right joystick Y - Arm
#define J2_X 3   // Left joystick X - Base
#define J2_Y 4   // Left joystick Y - Shoulder
#define ENC_A 7
#define ENC_B 10
#define ENC_BTN 20
#define CHERRY_BTN 6

// Receiver MAC Address (update if needed)
uint8_t roboArmMAC[] = {0x68, 0x25, 0xDD, 0x33, 0xFA, 0x24};

// Globals
volatile int encoderCount = 0;
bool encoderBtnPressed = false;
bool lastCherry = false;
bool gripperOpen = true;
int servo[6] = {180, 220, 290, 0, 0, 60}; // Persistent positions

// Normalize analogRead to -1.0 to 1.0
float norm(int val) {
  return map(val, 0, 4095, -100, 100) / 100.0;
}

// Interrupts
void IRAM_ATTR onEncoder() {
  int a = digitalRead(ENC_A);
  int b = digitalRead(ENC_B);
  if (a == b) encoderCount++;
  else encoderCount--;
}
void IRAM_ATTR onEncoderBtn() {
  encoderBtnPressed = true;
}

// ESP-NOW Send Callback
void onSent(const uint8_t *mac, esp_now_send_status_t status) {
  // Optional: OLED connection indicator
}

void setup() {
  Serial.begin(115200);
  Wire.begin(I2C_SDA, I2C_SCL);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_BTN, INPUT_PULLUP);
  pinMode(CHERRY_BTN, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(ENC_A), onEncoder, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_B), onEncoder, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_BTN), onEncoderBtn, FALLING);

  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.setRotation(2);
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 28);
  display.print("Controller Ready");
  display.display();
  delay(1000);

  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW Init Failed");
    while (true);
  }
  esp_now_register_send_cb(onSent);

  esp_now_peer_info_t peer;
  memcpy(peer.peer_addr, roboArmMAC, 6);
  peer.channel = 0;
  peer.encrypt = false;
  esp_now_add_peer(&peer);

  Serial.println("✅ Controller Initialized");
}

void loop() {
  float j1x = -norm(analogRead(J1_X)); // Wrist Rot
  float j1y = norm(analogRead(J1_Y));  // Arm
  float j2x = norm(analogRead(J2_X));  // Base
  float j2y = -norm(analogRead(J2_Y)); // Shoulder

  int wristEnc = constrain(encoderCount, -10, 10);
  encoderCount = 0;

  const float threshold = 0.05;
  const int step = 2;

  if (fabs(j2x) > threshold) servo[0] = constrain(servo[0] + int(j2x * step), 0, 360);  // Base
  if (fabs(j2y) > threshold) servo[1] = constrain(servo[1] + int(j2y * step), 0, 360);  // Shoulder
  if (fabs(j1y) > threshold) servo[2] = constrain(servo[2] + int(j1y * step), 0, 360);  // Arm
  if (fabs(j1x) > threshold) servo[3] = constrain(servo[3] + int(j1x * step), 0, 140);  // Wrist Rot
  servo[4] = constrain(servo[4] + int(wristEnc * 2), 0, 150);                           // Wrist

  if (encoderBtnPressed) {
    gripperOpen = !gripperOpen;
    encoderBtnPressed = false;
  }
  servo[5] = gripperOpen ? 60 : 0; // Gripper

  // Send data
 uint8_t servoPacket[6];
for (int i = 0; i < 6; i++) {
  servoPacket[i] = constrain(servo[i], 0, 255);  // Clamp and cast to 0–255
}
esp_now_send(roboArmMAC, servoPacket, sizeof(servoPacket));

  // Print Serial
  Serial.printf("B%d S%d A%d R%d W%d G%d\n",
    servo[0], servo[1], servo[2], servo[3], servo[4], servo[5]);

  // OLED Display
  display.clearDisplay();
  display.setCursor(0, 0);
  display.print("B:"); display.println(servo[0]);
  display.print("S:"); display.println(servo[1]);
  display.print("A:"); display.println(servo[2]);
  display.print("R:"); display.println(servo[3]);
  display.print("W:"); display.println(servo[4]);
  display.print("G:"); display.println(servo[5]);
  display.display();

  delay(50);
}