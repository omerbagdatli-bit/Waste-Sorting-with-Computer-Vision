#include <Servo.h>

// ============================================================
// PINLER
// ============================================================
const int TOP_SERVO_PIN    = 9;
const int BOTTOM_SERVO_PIN = 10;

// ============================================================
// SERVO KOMUTLARI
// ============================================================
const int STOP_VAL_TOP     = 90;
const int TOP_DIR_OPEN     = 80;    // topa
const int TOP_DIR_CLOSE    = 100;   // topb

const int STOP_VAL_BOTTOM  = 90;
const int BOTTOM_DIR_A     = 80;    // bota
const int BOTTOM_DIR_B     = 100;   // botb

// ============================================================
// ZAMAN KALIBRASYONU
// ============================================================

// Ust platform
const unsigned long TOP_OPEN_MS  = 2100;
const unsigned long TOP_CLOSE_MS = 3600;

// Alt platform
// HOME = glass
// A yonu: glass -> plastic -> paper -> metal
const unsigned long GLASS_TO_PLASTIC_MS = 1200;
const unsigned long GLASS_TO_PAPER_MS   = 2100;
const unsigned long GLASS_TO_METAL_MS   = 3000;

// Geri donusler: sizin son olcumlerinize gore
const unsigned long PLASTIC_TO_GLASS_MS = 2100;
const unsigned long PAPER_TO_GLASS_MS   = 3300;
const unsigned long METAL_TO_GLASS_MS   = 4800;

// Sistem zamanlari
const unsigned long DETECTION_HOLD_MS = 2500;
const unsigned long STEP_SETTLE_MS    = 300;

// ============================================================
// STATE
// ============================================================
enum State {
  IDLE,
  WAIT_FOR_CLEAR
};

State currentState = IDLE;

// ============================================================
// NESNELER
// ============================================================
Servo topServo;
Servo bottomServo;

// ============================================================
// TAKIP
// ============================================================
String currentLabel = "other";
String pendingLabel = "other";
String activeLabel  = "other";

unsigned long pendingSince = 0;

// ============================================================
// YARDIMCI
// ============================================================
bool isTargetClass(const String& label) {
  return (label == "plastic" || label == "paper" ||
          label == "metal"   || label == "glass");
}

void runTop(int direction, unsigned long durationMs) {
  topServo.attach(TOP_SERVO_PIN);
  topServo.write(direction);
  delay(durationMs);
  topServo.write(STOP_VAL_TOP);
  delay(STEP_SETTLE_MS);
  topServo.detach();
}

void runBottom(int direction, unsigned long durationMs) {
  if (durationMs == 0) return;
  bottomServo.attach(BOTTOM_SERVO_PIN);
  bottomServo.write(direction);
  delay(durationMs);
  bottomServo.write(STOP_VAL_BOTTOM);
  delay(STEP_SETTLE_MS);
  bottomServo.detach();
}

void stopAll() {
  topServo.attach(TOP_SERVO_PIN);
  bottomServo.attach(BOTTOM_SERVO_PIN);

  topServo.write(STOP_VAL_TOP);
  bottomServo.write(STOP_VAL_BOTTOM);

  delay(300);

  topServo.detach();
  bottomServo.detach();
}

void printHelp() {
  Serial.println();
  Serial.println("Komutlar:");
  Serial.println("glass / metal / paper / plastic / other");
  Serial.println("status");
  Serial.println("help");
  Serial.println();
  Serial.println("Manuel test:");
  Serial.println("1. metal (veya paper/plastic) yaz");
  Serial.println("2. 2.5 saniye sonra islem baslar");
  Serial.println("3. Atik dustu varsayinca other yaz");
  Serial.println("4. Sistem direkt idle'a doner");
  Serial.println();
}

void printStatus() {
  Serial.print("[STATUS] state=");
  Serial.print(currentState);
  Serial.print(" | currentLabel=");
  Serial.print(currentLabel);
  Serial.print(" | pendingLabel=");
  Serial.print(pendingLabel);
  Serial.print(" | activeLabel=");
  Serial.println(activeLabel);
}

// ============================================================
// ALT PLATFORM
// HOME = glass
// ============================================================
void moveBottomFromHomeToLabel(const String& label) {
  Serial.print("[BOTTOM] Home'dan hedefe gidiyor: ");
  Serial.println(label);

  if (label == "glass") {
    Serial.println("[BOTTOM] Glass zaten home konumu.");
    return;
  }

  if (label == "plastic") {
    runBottom(BOTTOM_DIR_A, GLASS_TO_PLASTIC_MS);
    return;
  }

  if (label == "paper") {
    runBottom(BOTTOM_DIR_A, GLASS_TO_PAPER_MS);
    return;
  }

  if (label == "metal") {
    runBottom(BOTTOM_DIR_A, GLASS_TO_METAL_MS);
    return;
  }
}

void moveBottomBackToHome(const String& label) {
  Serial.print("[BOTTOM] Home'a donuyor. Aktif label: ");
  Serial.println(label);

  if (label == "glass") {
    Serial.println("[BOTTOM] Zaten home konumunda.");
    return;
  }

  if (label == "plastic") {
    runBottom(BOTTOM_DIR_B, PLASTIC_TO_GLASS_MS);
    return;
  }

  if (label == "paper") {
    runBottom(BOTTOM_DIR_B, PAPER_TO_GLASS_MS);
    return;
  }

  if (label == "metal") {
    runBottom(BOTTOM_DIR_B, METAL_TO_GLASS_MS);
    return;
  }
}

// ============================================================
// UST PLATFORM
// ============================================================
void openTop() {
  Serial.println("[TOP] Ust platform aciliyor...");
  runTop(TOP_DIR_OPEN, TOP_OPEN_MS);
  Serial.println("[TOP] Acildi.");
}

void closeTop() {
  Serial.println("[TOP] Ust platform kapaniyor...");
  runTop(TOP_DIR_CLOSE, TOP_CLOSE_MS);
  Serial.println("[TOP] Kapandi.");
}

// ============================================================
// RESET
// ============================================================
void resetSystemToIdle() {
  Serial.println("[RESET] Sistem idle konuma donuyor...");

  closeTop();
  moveBottomBackToHome(activeLabel);

  activeLabel = "other";
  pendingLabel = "other";
  currentLabel = "other";
  pendingSince = 0;
  currentState = IDLE;

  Serial.println("[STATE] IDLE - yeni atik icin hazir.");
}

// ============================================================
// ANA ISLEME
// ============================================================
void processLabel(String label) {
  label.trim();
  label.toLowerCase();

  if (label.length() == 0) return;

  unsigned long now = millis();

  if (label == "help") {
    printHelp();
    return;
  }

  if (label == "status") {
    printStatus();
    return;
  }

  if (!isTargetClass(label) && label != "other") {
    Serial.print("[WARN] Gecersiz komut: ");
    Serial.println(label);
    return;
  }

  currentLabel = label;

  Serial.print("[RECV] ");
  Serial.print(label);
  Serial.print(" | state=");
  Serial.println(currentState);

  // ----------------------------------------------------------
  // WAIT_FOR_CLEAR
  // Manuel testte other gelir gelmez resetle
  // ----------------------------------------------------------
  if (currentState == WAIT_FOR_CLEAR) {
    if (label == "other") {
      resetSystemToIdle();
    }
    return;
  }

  // ----------------------------------------------------------
  // IDLE
  // ----------------------------------------------------------
  if (!isTargetClass(label)) {
    pendingLabel = "other";
    pendingSince = 0;
    return;
  }

  if (label != pendingLabel) {
    pendingLabel = label;
    pendingSince = now;
    Serial.print("[IDLE] Yeni class, onay bekleniyor: ");
    Serial.println(label);
    return;
  }

  if ((now - pendingSince) < DETECTION_HOLD_MS) {
    return;
  }

  Serial.print("[IDLE] Onaylandi: ");
  Serial.println(label);

  activeLabel = label;
  pendingLabel = "other";
  pendingSince = 0;

  moveBottomFromHomeToLabel(label);
  openTop();

  currentState = WAIT_FOR_CLEAR;
  Serial.println("[STATE] WAIT_FOR_CLEAR - other bekleniyor...");
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(9600);

  stopAll();

  Serial.println("===========================================");
  Serial.println("[INFO] Waste Sorter hazir.");
  Serial.println("[INFO] HOME = glass boslugun altinda.");
  Serial.println("[INFO] A yonu: glass -> plastic -> paper -> metal");
  Serial.println("[INFO] Kullanim: glass / metal / paper / plastic / other");
  Serial.println("[INFO] Manuel testte other gelir gelmez reset olur.");
  Serial.println("===========================================");
  printHelp();
}

// ============================================================
// LOOP
// ============================================================
void loop() {
  if (Serial.available() > 0) {
    String label = Serial.readStringUntil('\n');
    processLabel(label);
  }
}
