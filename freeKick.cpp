#include <FastLED.h>

//----------------------------------------------------------------------------------------
// 442 Football Park – FreeKick Game Controller (Arduino Mega 2560 Rev3)
// Multi-Strip WS2812B Class-Based System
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

const int LED_PINS[TARGET_COUNT] = {23, 25, 27};
const int SENSOR_PINS[TARGET_COUNT] = {22, 24, 26};
const int NUM_LEDS[TARGET_COUNT] = {60, 60, 60};
const int SCORES[TARGET_COUNT] = {10, 15, 20};

CRGB leds[TARGET_COUNT][MAX_LEDS];

//----------------------------------------------------------------------------------------
// Global Variables
//----------------------------------------------------------------------------------------
bool gameActive = false;
unsigned long lastHitTime[TARGET_COUNT] = {0};

// Forward declaration
void runBreathingOnce(CRGB color, int durationMs, float cycles);
void runBreathingSingleTarget(int targetIndex, CRGB color, int durationMs,
                              float cycles);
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

  void setColor(CRGB color) {
    for (int i = 0; i < numLeds; i++)
      ledBuffer[i] = color;
    FastLED.show();
  }

  void update() {
    if (!gameActive)
      return;
    bool current = (digitalRead(sensorPin) == LOW);
    if (current && !triggered) {
      triggered = true;
      handleHit();
    } else if (!current && triggered)
      triggered = false;
  }

  void handleHit() {
    unsigned long now = millis();
    if (now - lastHitTime[id] < HIT_DEBOUNCE_MS)
      return;
    lastHitTime[id] = now;

    Serial.print("SCORE:");
    Serial.println(score);

    runBreathingSingleTarget(id, CRGB::Green, 2500, 3);

    setColor(CRGB::White);
  }
};

//----------------------------------------------------------------------------------------
Target targets[TARGET_COUNT];
//----------------------------------------------------------------------------------------
// Led Control Functions
//----------------------------------------------------------------------------------------
void turnOnAllTargets(CRGB color) {
  for (int i = 0; i < TARGET_COUNT; i++)
    targets[i].setColor(color);
}

void turnOffAllTargets() {
  for (int i = 0; i < TARGET_COUNT; i++)
    targets[i].setColor(CRGB::Black);
}

//----------------------------------------------------------------------------------------
// Fast & Smooth Breathing Animation
//----------------------------------------------------------------------------------------
void runBreathingOnce(CRGB color, int durationMs, float cycles) {
  unsigned long start = millis();
  const uint8_t minBright = 40;  // how dark the dimmest point gets
  const uint8_t maxBright = 255; // how bright the brightest point gets
  const int frameDelay = 1;      // ms per frame → smaller = smoother
  // const float cycles = 3;       // how many full breaths per duration (1.5 =
  // quick)

  while (millis() - start < (unsigned long)durationMs) {
    float progress = (float)(millis() - start) / durationMs;
    float wave = (sin(progress * PI * 2 * cycles) + 1.0) / 2.0; // smooth sine
    uint8_t level = minBright + wave * (maxBright - minBright);

    FastLED.setBrightness(level);
    for (int i = 0; i < TARGET_COUNT; i++)
      for (int p = 0; p < NUM_LEDS[i]; p++)
        leds[i][p] = color;

    FastLED.show();
    delay(frameDelay);
  }

  FastLED.setBrightness(BRIGHTNESS);
  FastLED.show();
}

void runBreathingSingleTarget(int targetIndex, CRGB color, int durationMs,
                              float cycles) {
  unsigned long start = millis();
  const uint8_t minBright = 40;
  const uint8_t maxBright = 255;
  const int frameDelay = 1;

  while (millis() - start < (unsigned long)durationMs) {
    float progress = (float)(millis() - start) / durationMs;
    float wave = (sin(progress * PI * 2 * cycles) + 1.0) / 2.0;
    uint8_t level = minBright + wave * (maxBright - minBright);

    // global brightness
    CRGB c;
    c.r = (color.r * level) / 255;
    c.g = (color.g * level) / 255;
    c.b = (color.b * level) / 255;

    // set only for the specified target
    for (int p = 0; p < NUM_LEDS[targetIndex]; p++)
      leds[targetIndex][p] = c;

    FastLED.show();
    delay(frameDelay);
  }
}

//----------------------------------------------------------------------------------------
// Game Control Functions
//----------------------------------------------------------------------------------------
void startGameFunction() {
  gameActive = true;
  turnOnAllTargets(CRGB::White);
  Serial.println("Game started");
}

void stopGameFunction() {
  gameActive = false;
  Serial.println("Game ended – Red fade");
  runBreathingOnce(CRGB::Red, 5000, 3); // smooth red end fade
  turnOffAllTargets();
  Serial.println("END");
}

//----------------------------------------------------------------------------------------
// Door Control
//----------------------------------------------------------------------------------------
void openDoorFor10Sec() {
  // Assume: LOW = open, HIGH = closed
  digitalWrite(DOOR_PIN, HIGH); // OPEN
  doorOpen = true;
  doorOpenTime = millis();

  Serial.println("Door opened for 10 seconds");
}

//----------------------------------------------------------------------------------------
// Setup
//----------------------------------------------------------------------------------------
void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  FastLED.setBrightness(BRIGHTNESS);

  pinMode(DOOR_PIN, OUTPUT);
  digitalWrite(DOOR_PIN, LOW);

  for (int i = 0; i < TARGET_COUNT; i++)
    targets[i].begin(i, LED_PINS[i], NUM_LEDS[i], SENSOR_PINS[i], SCORES[i],
                     leds[i]);

  turnOffAllTargets();
  Serial.println("FreeKick Game is Ready ");
  Serial.println("Type 'help' for commands.");
}
//----------------------------------------------------------------------------------------
// Help Command
//----------------------------------------------------------------------------------------
void help() {
  Serial.println(" --------------------------------");
  Serial.println(" Available Commands:");
  Serial.println(" START or startGame - Start the game");
  Serial.println(" END or stopGame - End the game (smooth red fade)");
  Serial.println(" RED / GREEN / WHITE / OFF - Set all LEDs or turn off");
  Serial.println(
      " BREATH_RED / BREATH_GREEN / BREATH_WHITE - Short breathing effect");
  Serial.println(" OPENDOOR   - Open door for 10 seconds");

  Serial.println(" --------------------------------");
}
//----------------------------------------------------------------------------------------
// Serial Command Handler
//----------------------------------------------------------------------------------------
void handleSerial() {
  if (Serial.available() > 0) {
    String input = Serial.readStringUntil('\n');
    input.trim();
    if (input.length() == 0)
      return;
    if (gameActive) {
      if (input.equalsIgnoreCase("END")) {
        stopGameFunction();
      } else {
        Serial.println(" Game is active — only 'END' command allowed.");
      }
      return; // prevent any other commands
    }
    if (input.equalsIgnoreCase("START"))
      startGameFunction();
    else if (input.equalsIgnoreCase("END"))
      stopGameFunction();
    else if (input.equalsIgnoreCase("RED")) {
      turnOnAllTargets(CRGB::Red);
      Serial.println("All LEDs → RED");
    } else if (input.equalsIgnoreCase("GREEN")) {
      turnOnAllTargets(CRGB::Green);
      Serial.println("All LEDs → GREEN");
    } else if (input.equalsIgnoreCase("WHITE")) {
      turnOnAllTargets(CRGB::White);
      Serial.println("All LEDs → WHITE");
    } else if (input.equalsIgnoreCase("OFF")) {
      turnOffAllTargets();
      Serial.println("All LEDs OFF");
    } else if (input.equalsIgnoreCase("BREATH_RED")) {
      runBreathingOnce(CRGB::Red, 5000, 5);
      Serial.println("Breathing RED done");
    } else if (input.equalsIgnoreCase("BREATH_GREEN")) {
      runBreathingOnce(CRGB::Green, 5000, 5);
      Serial.println("Breathing GREEN done");
    } else if (input.equalsIgnoreCase("BREATH_WHITE")) {
      runBreathingOnce(CRGB::White, 5000, 5);
      Serial.println("Breathing WHITE done");
      // Door command (non-blocking 10 seconds)
    } else if (input == "OPENDOOR") {
      openDoorFor10Sec();
    } else if (input.equalsIgnoreCase("HELP"))
      help();
    else {
      Serial.print("Invalid command: ");
      Serial.println(input);
    }
  }
}
//----------------------------------------------------------------------------------------
// Main Loop
//----------------------------------------------------------------------------------------
void loop() {
  handleSerial();
  if (gameActive)
    for (int i = 0; i < TARGET_COUNT; i++)
      targets[i].update();

  // Auto close door
  if (doorOpen && millis() - doorOpenTime >= DOOR_OPEN_MS) {
    digitalWrite(DOOR_PIN, LOW); // CLOSE
    doorOpen = false;
    Serial.println("Door closed");
  }
}
