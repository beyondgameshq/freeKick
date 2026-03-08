#include <FastLED.h>

//----------------------------------------------------------------------------------------
// 442 Football Park – FreeKick Game Controller (Arduino Mega 2560 Rev3)
//
// FIX (per your last request):
// - When game STARTS:
//     * Target 1 & 2  -> WHITE
//     * Target 3      -> YELLOW
//     * Extra strip (Pin29) does wipe then ends at 60% white
// - When game ENDS:
//     * END blink: all targets + extra strip blink RED together (same time) 3
//     times
//     * After END: ALL targets OFF (including Target 3) + Extra OFF
// - HIT behavior (kept):
//     * Target 1/2 hit: blink GREEN on that target only (3 times) then restore
//     to its START color (WHITE)
//     * Target 3 hit: blink YELLOW on Target3 + Extra strip together (3 times)
//     then restore (Target3 YELLOW, Extra 60% white)
//----------------------------------------------------------------------------------------

#define SERIAL_BAUD_RATE 115200
#define BRIGHTNESS 100
#define HIT_DEBOUNCE_MS 600

//----------------------------------------------------------------------------------------
// Pin and LED Configuration
//----------------------------------------------------------------------------------------
#define TARGET_COUNT 3
#define MAX_LEDS 100

// Door control
#define DOOR_PIN 21
bool doorOpen = false;
unsigned long doorOpenTime = 0;
#define DOOR_OPEN_MS 3000UL

// Targets (3)
const int LED_PINS[TARGET_COUNT] = {23, 25, 27};
const int SENSOR_PINS[TARGET_COUNT] = {22, 24, 26};
const int NUM_LEDS[TARGET_COUNT] = {60, 60, 60};
const int SCORES[TARGET_COUNT] = {1, 1, 2};

CRGB leds[TARGET_COUNT][MAX_LEDS];

//----------------------------------------------------------------------------------------
// Extra strip (Pin 29) - used with Target 3
//----------------------------------------------------------------------------------------
#define EXTRA_STRIP_PIN 29
#define EXTRA_STRIP_LEDS 80
CRGB extraStrip[EXTRA_STRIP_LEDS];

// White “settle” level = 60%
static inline CRGB white60() { return CRGB(50, 50, 50); } // 255 * 0.60 = 153

// Start colors
static inline CRGB startColorForTarget(int idx) {
  return (idx == 2) ? CRGB::Yellow
                    : CRGB::White; // Target3 yellow, others white
}

//----------------------------------------------------------------------------------------
// Global Variables
//----------------------------------------------------------------------------------------
bool gameActive = false;
unsigned long lastHitTime[TARGET_COUNT] = {0};

//----------------------------------------------------------------------------------------
// Helpers / Animations
//----------------------------------------------------------------------------------------
void setTargetColor(int targetIndex, CRGB color);
void setAllTargetsStartColors();
void turnOffAllTargets();

void restoreTargetToStartColor(int targetIndex);
void restoreExtraToWhite60();

void extraStripOff();
void extraStripWipeWhiteTo60(uint16_t stepDelayMs);

void blinkTargetOnly(int targetIndex, CRGB color, uint8_t times, uint16_t onMs,
                     uint16_t offMs);
void blinkTargetAndExtra(int targetIndex, CRGB color, uint8_t times,
                         uint16_t onMs, uint16_t offMs);
void blinkAllTargetsAndExtraSameTime(CRGB color, uint8_t times, uint16_t onMs,
                                     uint16_t offMs);

//----------------------------------------------------------------------------------------
// Target Class
//----------------------------------------------------------------------------------------
class Target {
public:
  int id, ledPin, numLeds, sensorPin, score;
  bool triggered;
  CRGB *ledBuffer;

  void begin(int index, int pin, int count, int sensor, int sc, CRGB *buffer) {
    id = index;
    ledPin = pin;
    numLeds = count;
    sensorPin = sensor;
    score = sc;
    triggered = false;
    ledBuffer = buffer;

    pinMode(sensorPin, INPUT_PULLUP);

    // Fixed static pin mapping (must be compile-time)
    switch (index) {
    case 0:
      FastLED.addLeds<WS2812B, 23, BRG>(ledBuffer, count);
      break;
    case 1:
      FastLED.addLeds<WS2812B, 25, BRG>(ledBuffer, count);
      break;
    case 2:
      FastLED.addLeds<WS2812B, 27, BRG>(ledBuffer, count);
      break;
    }
    FastLED.setCorrection(TypicalLEDStrip);
  }

  void update() {
    if (!gameActive)
      return;

    bool current = (digitalRead(sensorPin) == LOW);
    if (current && !triggered) {
      triggered = true;
      handleHit();
    } else if (!current && triggered) {
      triggered = false;
    }
  }

  void handleHit() {
    unsigned long now = millis();
    if (now - lastHitTime[id] < HIT_DEBOUNCE_MS)
      return;
    lastHitTime[id] = now;

    Serial.print("SCORE:");
    Serial.println(score);

    // Target 1/2 => GREEN blink on target only
    if (id == 0 || id == 1) {
      blinkTargetOnly(id, CRGB::Green, 3, 180, 140);
      restoreTargetToStartColor(id); // back to WHITE
      return;
    }

    // Target 3 => YELLOW blink on target + extra strip together
    if (id == 2) {
      blinkTargetAndExtra(2, CRGB::Green, 3, 180, 140);
      restoreTargetToStartColor(2); // back to YELLOW (start state)
      restoreExtraToWhite60();      // back to 60% white
      return;
    }
  }
};

Target targets[TARGET_COUNT];

//----------------------------------------------------------------------------------------
// Basic LED Control
//----------------------------------------------------------------------------------------
void setTargetColor(int targetIndex, CRGB color) {
  for (int p = 0; p < NUM_LEDS[targetIndex]; p++)
    leds[targetIndex][p] = color;
  FastLED.show();
}

void setAllTargetsStartColors() {
  for (int i = 0; i < TARGET_COUNT; i++) {
    CRGB c = startColorForTarget(i);
    for (int p = 0; p < NUM_LEDS[i]; p++)
      leds[i][p] = c;
  }
  FastLED.show();
}

void turnOffAllTargets() {
  for (int i = 0; i < TARGET_COUNT; i++)
    for (int p = 0; p < NUM_LEDS[i]; p++)
      leds[i][p] = CRGB::Black;

  FastLED.show();
}

void restoreTargetToStartColor(int targetIndex) {
  CRGB c = startColorForTarget(targetIndex);
  for (int p = 0; p < NUM_LEDS[targetIndex]; p++)
    leds[targetIndex][p] = c;
  FastLED.show();
}

void restoreExtraToWhite60() {
  for (int i = 0; i < EXTRA_STRIP_LEDS; i++)
    extraStrip[i] = white60();
  FastLED.show();
}

//----------------------------------------------------------------------------------------
// Extra Strip Helpers (Pin 29)
//----------------------------------------------------------------------------------------
void extraStripOff() {
  for (int i = 0; i < EXTRA_STRIP_LEDS; i++)
    extraStrip[i] = CRGB::Black;
  FastLED.show();
}

// START wipe for extra strip:
// - current LED bright white
// - previous settle to 60% white
// - ends all 60% white
void extraStripWipeWhiteTo60(uint16_t stepDelayMs) {
  for (int i = 0; i < EXTRA_STRIP_LEDS; i++)
    extraStrip[i] = CRGB::Black;
  FastLED.show();

  for (int i = 0; i < EXTRA_STRIP_LEDS; i++) {
    for (int j = 0; j < i; j++)
      extraStrip[j] = white60();
    extraStrip[i] = CRGB::White;
    for (int k = i + 1; k < EXTRA_STRIP_LEDS; k++)
      extraStrip[k] = CRGB::Black;

    FastLED.show();
    delay(stepDelayMs);
  }

  restoreExtraToWhite60();
}

//----------------------------------------------------------------------------------------
// Blink Helpers
//----------------------------------------------------------------------------------------
void blinkTargetOnly(int targetIndex, CRGB color, uint8_t times, uint16_t onMs,
                     uint16_t offMs) {
  for (uint8_t t = 0; t < times; t++) {
    // ON
    for (int p = 0; p < NUM_LEDS[targetIndex]; p++)
      leds[targetIndex][p] = color;
    FastLED.show();
    delay(onMs);

    // OFF
    for (int p = 0; p < NUM_LEDS[targetIndex]; p++)
      leds[targetIndex][p] = CRGB::Black;
    FastLED.show();
    delay(offMs);
  }
}

void blinkTargetAndExtra(int targetIndex, CRGB color, uint8_t times,
                         uint16_t onMs, uint16_t offMs) {
  for (uint8_t t = 0; t < times; t++) {
    // ON
    for (int p = 0; p < NUM_LEDS[targetIndex]; p++)
      leds[targetIndex][p] = color;
    for (int i = 0; i < EXTRA_STRIP_LEDS; i++)
      extraStrip[i] = color;
    FastLED.show();
    delay(onMs);

    // OFF
    for (int p = 0; p < NUM_LEDS[targetIndex]; p++)
      leds[targetIndex][p] = CRGB::Black;
    for (int i = 0; i < EXTRA_STRIP_LEDS; i++)
      extraStrip[i] = CRGB::Black;
    FastLED.show();
    delay(offMs);
  }
}

// END: blink ALL targets + extra at same time
void blinkAllTargetsAndExtraSameTime(CRGB color, uint8_t times, uint16_t onMs,
                                     uint16_t offMs) {
  for (uint8_t t = 0; t < times; t++) {
    // ON
    for (int i = 0; i < TARGET_COUNT; i++)
      for (int p = 0; p < NUM_LEDS[i]; p++)
        leds[i][p] = color;

    for (int i = 0; i < EXTRA_STRIP_LEDS; i++)
      extraStrip[i] = color;

    FastLED.show();
    delay(onMs);

    // OFF
    for (int i = 0; i < TARGET_COUNT; i++)
      for (int p = 0; p < NUM_LEDS[i]; p++)
        leds[i][p] = CRGB::Black;

    for (int i = 0; i < EXTRA_STRIP_LEDS; i++)
      extraStrip[i] = CRGB::Black;

    FastLED.show();
    delay(offMs);
  }
}

//----------------------------------------------------------------------------------------
// Game Control
//----------------------------------------------------------------------------------------
void startGameFunction() {
  gameActive = true;

  // Start colors: T1/T2 white, T3 yellow
  setAllTargetsStartColors();

  // Extra strip start animation (ends at 60% white)
  extraStripWipeWhiteTo60(18); // lower = faster

  Serial.println("Game started");
}

void stopGameFunction() {
  gameActive = false;

  Serial.println("Game ended – blink RED x3");

  // Blink all targets + extra together (same time)
  blinkAllTargetsAndExtraSameTime(CRGB::Red, 3, 180, 140);

  // After END: OFF everything (Target3 OFF like others)
  turnOffAllTargets();
  extraStripOff();

  Serial.println("END");
}

//----------------------------------------------------------------------------------------
// Door Control
//----------------------------------------------------------------------------------------
void openDoorFor10Sec() {
  digitalWrite(DOOR_PIN, HIGH); // OPEN
  doorOpen = true;
  doorOpenTime = millis();
  Serial.println("Door opened");
}

//----------------------------------------------------------------------------------------
// Setup
//----------------------------------------------------------------------------------------
void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  FastLED.setBrightness(BRIGHTNESS);

  pinMode(DOOR_PIN, OUTPUT);
  digitalWrite(DOOR_PIN, LOW);

  // Targets init
  for (int i = 0; i < TARGET_COUNT; i++) {
    targets[i].begin(i, LED_PINS[i], NUM_LEDS[i], SENSOR_PINS[i], SCORES[i],
                     leds[i]);
  }

  // Extra strip init (Pin 29)
  FastLED.addLeds<WS2812B, EXTRA_STRIP_PIN, BRG>(extraStrip, EXTRA_STRIP_LEDS);
  FastLED.setCorrection(TypicalLEDStrip);

  turnOffAllTargets();
  extraStripOff();

  Serial.println("FreeKick Game is Ready");
  Serial.println("Type 'help' for commands.");
}

//----------------------------------------------------------------------------------------
// Help
//----------------------------------------------------------------------------------------
void help() {
  Serial.println(" --------------------------------");
  Serial.println(" Available Commands:");
  Serial.println(" START   - Start the game");
  Serial.println(" END     - End the game (red blink x3 then OFF)");
  Serial.println(" OPENDOOR - Open door (auto-close by DOOR_OPEN_MS)");
  Serial.println(" HELP    - Show this help");
  Serial.println(" --------------------------------");
}

//----------------------------------------------------------------------------------------
// Serial Handler
//----------------------------------------------------------------------------------------
void handleSerial() {
  if (!Serial.available())
    return;

  String input = Serial.readStringUntil('\n');
  input.trim();
  if (input.length() == 0)
    return;

  if (gameActive) {
    if (input.equalsIgnoreCase("END"))
      stopGameFunction();
    else if (input.equalsIgnoreCase("OPENDOOR"))
      openDoorFor10Sec();
    else
      Serial.println("Game is active — only 'END' command allowed.");
    return;
  }

  if (input.equalsIgnoreCase("START"))
    startGameFunction();
  else if (input.equalsIgnoreCase("END"))
    stopGameFunction();
  else if (input.equalsIgnoreCase("OPENDOOR"))
    openDoorFor10Sec();
  else if (input.equalsIgnoreCase("HELP"))
    help();
  else {
    Serial.print("Invalid command: ");
    Serial.println(input);
  }
}

//----------------------------------------------------------------------------------------
// Loop
//----------------------------------------------------------------------------------------
void loop() {
  handleSerial();

  if (gameActive) {
    for (int i = 0; i < TARGET_COUNT; i++)
      targets[i].update();
  }

  // Auto close door
  if (doorOpen && millis() - doorOpenTime >= DOOR_OPEN_MS) {
    digitalWrite(DOOR_PIN, LOW); // CLOSE
    doorOpen = false;
    Serial.println("Door closed");
  }
}