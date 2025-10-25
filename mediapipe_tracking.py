import cv2
import mediapipe as mp
import serial
import time
import math

# Serial connection to Arduino (adjust port if needed)
try:
    ser = serial.Serial('/dev/tty.usbserial-0001', 115200, timeout=1)
    time.sleep(2)
except serial.SerialException as e:
    print("Error opening serial port: ", e)
    ser = None

# MediaPipe Hand Detection
mp_hands = mp.solutions.hands
hands = mp_hands.Hands(static_image_mode=False,
                       max_num_hands=1,
                       min_detection_confidence=0.7,
                       min_tracking_confidence=0.7)
mp_draw = mp.solutions.drawing_utils

# Try to open default camera
cap = cv2.VideoCapture(1)


# Helper function to count extended fingers
def get_extended_fingers(lm):
    count = 0
    for tip, pip in [(8, 6), (12, 10), (16, 14), (20, 18)]:
        if lm[pip].y - lm[tip].y > 0.03:
            count += 1
    # Thumb
    if abs(lm[4].x - lm[3].x) > 0.04 and lm[4].x > lm[3].x:
        count += 1
    return count

def send_command(cmd):
    if ser is not None:
        try:
            ser.write((cmd + "\n").encode())
            print("Sent:", cmd)
        except Exception as e:
            print("Error sending:", cmd, "Error:", e)
    else:
        print("Serial port not available.")

def calculate_angle(a, b, c):
    ang = math.degrees(math.atan2(c.y - b.y, c.x - b.x) -
                       math.atan2(a.y - b.y, a.x - b.x))
    return abs(ang) if ang >= 0 else abs(360 + ang)

while True:
    success, img = cap.read()
    if not success:
        break

    img_rgb = cv2.cvtColor(img, cv2.COLOR_BGR2RGB)
    results = hands.process(img_rgb)

    if results.multi_hand_landmarks:
        hand = results.multi_hand_landmarks[0]
        lm = hand.landmark

        gesture = ""
        fingers = get_extended_fingers(lm)

        # Fist: All servos to closed position, G60
        if fingers == 0:
            gesture = "Fist"
            # Base, Shoulder, Arm, Wrist Rotation, Wrist, Gripper
            send_command("B180")
            send_command("S220")
            cv2.putText(img, f"S: 220", (10, 60), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
            send_command("A290")
            cv2.putText(img, f"A: 290", (10, 90), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
            send_command("R0")
            cv2.putText(img, f"R: 0", (10, 120), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
            send_command("W0")
            cv2.putText(img, f"W: 0", (10, 150), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
            send_command("G60")
            cv2.putText(img, f"G: 60", (10, 180), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
        # Single Finger: Shoulder and Base control, clamp 0-360
        elif fingers == 1:
            gesture = "Single Finger"
            y_val = lm[8].y
            x_val = lm[8].x
            shoulder = int(y_val * 360)
            base = int(x_val * 360)
            shoulder = max(0, min(360, shoulder))
            base = max(0, min(360, base))
            send_command(f"S{shoulder}")
            send_command(f"B{base}")
            cv2.putText(img, f"S: {shoulder}", (10, 60), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
            cv2.putText(img, f"B: {base}", (10, 90), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
        # Two Fingers: Arm control, clamp 0-320
        elif fingers == 2:
            gesture = "Two Fingers"
            y_val = lm[12].y
            arm = int(y_val * 320)
            arm = max(0, min(320, arm))
            send_command(f"A{arm}")
            cv2.putText(img, f"A: {arm}", (10, 90), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
        # Three Fingers: Wrist rotation, clamp 0-140
        elif fingers == 3:
            gesture = "Three Fingers"
            x_val = lm[12].x
            wrist_rot = int(x_val * 140)
            wrist_rot = max(0, min(140, wrist_rot))
            send_command(f"R{wrist_rot}")
            cv2.putText(img, f"R: {wrist_rot}", (10, 120), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
        # Four Fingers: Gripper control based on X-direction movement
        elif fingers == 4:
            gesture = "Four Fingers"
            x_val = lm[12].x
            gripper = int(x_val * 80) + 20  # maps to 20–100
            gripper = max(20, min(100, gripper))
            send_command(f"G{gripper}")
            cv2.putText(img, f"G: {gripper}", (10, 180), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)
        # Open Palm: Gripper open/close based on thumb-index distance (dynamic control)
        elif fingers == 5:
            gesture = "Open Palm"
            dist = math.sqrt((lm[4].x - lm[8].x)**2 + (lm[4].y - lm[8].y)**2)
            gripper = int(dist * 1000) + 20  # maps to 20–100 based on thumb-index distance
            gripper = max(20, min(100, gripper))
            send_command(f"G{gripper}")
            cv2.putText(img, f"G: {gripper}", (10, 180), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255,255,255), 2)

        cv2.putText(img, f"Gesture: {gesture}", (10, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (0,255,0), 2)
        mp_draw.draw_landmarks(img, hand, mp_hands.HAND_CONNECTIONS)

    cv2.imshow("MediaPipe Arm Control", img)
    if cv2.waitKey(5) & 0xFF == 27:
        break

cap.release()
if ser is not None:
    ser.close()
cv2.destroyAllWindows()