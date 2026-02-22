/*
 * ESP8266 Emotion Robot
 * ---------------------
 * Robot s RGB OLED displejem (SSD1331), DHT22 senzorem a 360° servem.
 * Zobrazuje animovane oci s emocemi podle teploty, nahodnym pohybem serva
 * a ruzne easter eggy.
 *
 * Hardware:
 *   Display SSD1331 (96x64 RGB OLED) - HW SPI
 *     CS=D8, DC=D1, RES=D2, MOSI=D7, SCLK=D5
 *   DHT22 senzor - DAT=D6
 *   360° Servo   - Signal=D4
 */

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1331.h>
#include <DHT.h>
#include <Servo.h>

// =============================================================================
//  PIN DEFINITIONS
// =============================================================================
#define CS_PIN    D8   // GPIO15
#define DC_PIN    D1   // GPIO5
#define RST_PIN   D2   // GPIO4
// MOSI = D7 (GPIO13), SCLK = D5 (GPIO14) -- hardware SPI, automatic

#define DHT_PIN   D6   // GPIO12
#define DHTTYPE   DHT22

#define SERVO_PIN D4   // GPIO2

// =============================================================================
//  DISPLAY SETUP
// =============================================================================
#define SCREEN_WIDTH  96
#define SCREEN_HEIGHT 64

// RGB565 Color Definitions
#define COLOR_BLACK      0x0000
#define COLOR_WHITE      0xFFFF
#define COLOR_RED        0xF800
#define COLOR_DARK_RED   0xA000
#define COLOR_ORANGE     0xFD20
#define COLOR_YELLOW     0xFFE0
#define COLOR_GREEN      0x07E0
#define COLOR_LIGHT_BLUE 0x7BFF
#define COLOR_BLUE       0x001F
#define COLOR_CYAN       0x07FF
#define COLOR_PURPLE     0x780F
#define COLOR_STATUS_TEXT 0x528A  // teplota/vlhkost dole - tlusta sedici seda

// Hardware SPI constructor (MOSI and SCLK are automatic on D7/D5)
Adafruit_SSD1331 display = Adafruit_SSD1331(&SPI, CS_PIN, DC_PIN, RST_PIN);

// Offscreen framebuffer in RAM (96x64x2 = 12KB)
// RoboEyes draws here, then we push the whole frame to the display at once
// This eliminates all flicker and tearing
GFXcanvas16 canvas(SCREEN_WIDTH, SCREEN_HEIGHT);

// =============================================================================
//  ROBOEYES SETUP
// =============================================================================
#include <FluxGarage_RoboEyes.h>
RoboEyes<GFXcanvas16> roboEyes(canvas); // draws to RAM canvas, not directly to display

// =============================================================================
//  DHT22 SETUP
// =============================================================================
DHT dht(DHT_PIN, DHTTYPE);

// =============================================================================
//  SERVO SETUP - papouščí rozhlížení v malém rozsahu (~120°)
// =============================================================================
Servo servo;
// Virtuální úhel hlavy – POUZE 120° rozsah (30–150°), nikdy 360°
const float PARROT_ANGLE_MIN = 30.0f;
const float PARROT_ANGLE_MAX = 150.0f;
const float PARROT_ANGLE_CENTER = 90.0f;
float virtualAngle = PARROT_ANGLE_CENTER;
int servoSpeed = 90;           // 90=stop, <90=left, >90=right
unsigned long servoChangeTimer = 0;

// Stavový stroj pro rozhlížení
enum ParrotServoState { PARROT_IDLE, PARROT_LOOK, PARROT_DANCE };
ParrotServoState parrotState = PARROT_IDLE;
float parrotTargetAngle = PARROT_ANGLE_CENTER;
unsigned long parrotPhaseTimer = 0;
int parrotDanceStep = 0;
const int PARROT_DANCE_STEPS = 8;
const int PARROT_DANCE_CHANCE_PERCENT = 2;  // 2% šance na taneček při přechodu z IDLE

// =============================================================================
//  TEMPERATURE & HUMIDITY STATE
// =============================================================================
float currentTemp = 22.0;      // current temperature in °C
float currentHumidity = 50.0;  // current humidity in %
bool dhtReadOk = false;        // last DHT read success flag
unsigned long tempReadTimer = 0;
const int TEMP_READ_INTERVAL = 5000; // read every 5 seconds

// =============================================================================
//  EMOTION STATE
// =============================================================================
enum EmotionZone {
  ZONE_FROZEN,     // < 0°C
  ZONE_COLD,       // 0-15°C
  ZONE_COMFORT,    // 15-26°C
  ZONE_WARM,       // 26-33°C
  ZONE_HOT         // > 33°C
};
EmotionZone currentZone = ZONE_COMFORT;
EmotionZone previousZone = ZONE_COMFORT;
uint16_t currentEyeColor = COLOR_WHITE;
unsigned long emotionChangeTimer = 0;

// =============================================================================
//  EASTER EGG & RANDOM EVENT TIMERS
// =============================================================================
unsigned long winkTimer = 0;
int winkInterval = 12000;          // base interval for random wink (častěji)
unsigned long sneezeTimer = 0;
int sneezeInterval = 15000;       // base interval for sneeze check (častěji)
bool sneezeActive = false;
unsigned long sneezePhaseTimer = 0;
byte sneezePhase = 0;

unsigned long happyDanceTimer = 0;
bool happyDancePlayed = false;

bool easter42Played = false;
unsigned long easter42Timer = 0;
byte easter42Phase = 0;

// Sleepy mode - after long period without temp change
unsigned long lastTempChangeTime = 0;
float lastSignificantTemp = 22.0;
bool isSleepy = false;

// Moucha – létá po obrazovce, robot se občas ohání
unsigned long flyEventTimer = 0;
bool flyActive = false;
byte flyPhase = 0;           // 0=létá, 1=ohání (mrknutí), 2=hotovo
unsigned long flyPhaseTimer = 0;
int flyX = 48, flyY = 32;
const int FLY_MIN_X = 12, FLY_MAX_X = 82, FLY_MIN_Y = 10, FLY_MAX_Y = 50;

// Drobné animace očí – občas pohled nahoru / do strany
unsigned long lookAroundTimer = 0;
bool lookAroundActive = false;
unsigned long lookAroundPhaseTimer = 0;
byte lookAroundPhase = 0;

// Startup animation state
bool startupDone = false;
unsigned long startupTimer = 0;
byte startupPhase = 0;

// =============================================================================
//  FORWARD DECLARATIONS
// =============================================================================
void updateServo();
void updateEyeTracking();
void readTemperature();
void updateEmotions();
void checkEasterEggs();
void randomEvents();
void updateFlyEvent();
void drawFlyOnCanvas();
void updateLookAround();
void playStartupAnimation();
uint16_t getColorForTemp(float temp);
EmotionZone getZoneForTemp(float temp);
void applyEmotionZone(EmotionZone zone);

// =============================================================================
//  SETUP
// =============================================================================
void setup() {
  Serial.begin(115200);
  Serial.println(F("\n=== ESP8266 Emotion Robot ==="));

  // Seed random from analog noise
  randomSeed(analogRead(A0));

  // Initialize display
  display.begin();
  display.fillScreen(COLOR_BLACK);
  Serial.println(F("Display OK (SSD1331 96x64)"));

  // Initialize RoboEyes (draws to canvas in RAM)
  // Set internal FPS high (200) -- actual framerate controlled by our own timer in loop()
  roboEyes.begin(SCREEN_WIDTH, SCREEN_HEIGHT, 200);
  roboEyes.setAutoblinker(ON, 3, 2);
  roboEyes.setWidth(28, 28);       // slightly smaller for 96px width
  roboEyes.setHeight(28, 28);
  roboEyes.setBorderradius(6, 6);
  roboEyes.setSpacebetween(8);
  roboEyes.setCuriosity(ON);
  roboEyes.setDisplayColors(COLOR_BLACK, COLOR_WHITE);
  roboEyes.close(); // start closed for startup animation

  // Initialize DHT22
  dht.begin();
  Serial.println(F("DHT22 OK"));

  // Initialize Servo
  servo.attach(SERVO_PIN);
  servo.write(90); // start stopped
  Serial.println(F("Servo OK (360° on D4)"));

  // Initialize timers
  unsigned long now = millis();
  tempReadTimer = now;
  parrotState = PARROT_IDLE;
  servoChangeTimer = now + 200;   // první pohyb už po 0,2 s
  winkTimer = now + random(5000, 14000);
  sneezeTimer = now + random(6000, 18000);
  flyEventTimer = now + random(18000, 35000);
  lookAroundTimer = now + random(12000, 30000);
  lastTempChangeTime = now;
  startupTimer = now;

  Serial.println(F("=== Robot Ready! ===\n"));
}

// =============================================================================
//  FRAME TIMING
// =============================================================================
#define TARGET_FPS 25
#define FRAME_INTERVAL_MS (1000 / TARGET_FPS)  // ~40ms per frame
unsigned long lastFrameTime = 0;

// Push the offscreen canvas to the real display in one SPI burst
void blitCanvasToDisplay() {
  display.drawRGBBitmap(0, 0, canvas.getBuffer(), SCREEN_WIDTH, SCREEN_HEIGHT);
}

// Malymi cislama dole: teplota vlevo (stupne), vlhkost vpravo (procenta)
void drawTempHumidityOnCanvas() {
  const int y = SCREEN_HEIGHT - 9;  // jedna radka od spodu
  canvas.setTextSize(1);
  canvas.setTextColor(COLOR_STATUS_TEXT);
  canvas.setCursor(2, y);
  if (dhtReadOk) {
    canvas.print(currentTemp, 1);  // jen cislo ve stupnich
  } else {
    canvas.print(F("--"));
  }
  if (dhtReadOk) {
    canvas.setCursor(SCREEN_WIDTH - 24, y);  // "100%" = 4 znaky
    canvas.print((int)(currentHumidity + 0.5f));
    canvas.print(F("%"));
  }
}

// =============================================================================
//  MAIN LOOP
// =============================================================================
void loop() {
  // Non-display logic runs every iteration (fast, no delay)
  updateServo();
  readTemperature();

  // Frame-rate limited section: draw eyes + push to display
  unsigned long now = millis();
  if (now - lastFrameTime >= FRAME_INTERVAL_MS) {
    lastFrameTime = now;

    // Virtualní úhel 1x za frame; vždy jen 120° rozsah (30–150°), nikdy 360°
    float delta = (servoSpeed - 90) * 0.10f;  // větší krok = viditelný pohyb
    virtualAngle += delta;
    if (virtualAngle < PARROT_ANGLE_MIN) virtualAngle = PARROT_ANGLE_MIN;
    if (virtualAngle > PARROT_ANGLE_MAX) virtualAngle = PARROT_ANGLE_MAX;

    if (!startupDone) {
      playStartupAnimation();
    } else {
      if (!sneezeActive && !flyActive && !lookAroundActive) updateEyeTracking();
      if (flyActive) updateFlyEvent();
      updateLookAround();
      updateEmotions();
      checkEasterEggs();
      randomEvents();
    }

    roboEyes.update();       // draw eyes to canvas (RAM -- instant, no flicker)
    if (flyActive && flyPhase == 0) drawFlyOnCanvas();
    drawTempHumidityOnCanvas(); // teplota vlevo, vlhkost vpravo
    blitCanvasToDisplay();   // push entire frame to display at once
  }
}

// =============================================================================
//  STARTUP ANIMATION
// =============================================================================
void playStartupAnimation() {
  unsigned long elapsed = millis() - startupTimer;

  switch (startupPhase) {
    case 0: // Wait 1 second with closed eyes
      if (elapsed > 1000) {
        roboEyes.setDisplayColors(COLOR_BLACK, COLOR_CYAN);
        roboEyes.open();
        startupPhase = 1;
        startupTimer = millis();
      }
      break;

    case 1: // Eyes open with cyan color, wait
      if (elapsed > 1500) {
        roboEyes.setDisplayColors(COLOR_BLACK, COLOR_GREEN);
        roboEyes.setMood(HAPPY);
        startupPhase = 2;
        startupTimer = millis();
      }
      break;

    case 2: // Happy laugh in green
      if (elapsed > 2000) {
        roboEyes.setDisplayColors(COLOR_BLACK, COLOR_WHITE);
        roboEyes.setMood(DEFAULT);
        roboEyes.setIdleMode(OFF);  // oci ridi jen servo, ne nahoda
        startupDone = true;
        // Read first temperature
        readTemperature();
      }
      break;
  }
}

// =============================================================================
//  SERVO - PAPOUŠČÍ ROZHLÍŽENÍ (malý rozsah ~120°, různé rychlosti, vzácně taneček)
// =============================================================================
void updateServo() {
  unsigned long now = millis();

  switch (parrotState) {
    case PARROT_IDLE: {
      servo.write(90);
      servoSpeed = 90;
      if (now < servoChangeTimer) break;
      // Čekání skončilo – buď normální rozhlédnutí, nebo vzácně taneček
      if (random(100) < PARROT_DANCE_CHANCE_PERCENT) {
        parrotState = PARROT_DANCE;
        parrotDanceStep = 0;
        parrotPhaseTimer = now;
        Serial.println(F("*papoušek taneček*"));
      } else {
        parrotState = PARROT_LOOK;
        // Cíl jen v rozsahu 30–150° (120° max, nikdy 360°)
        parrotTargetAngle = PARROT_ANGLE_MIN + random((int)(PARROT_ANGLE_MAX - PARROT_ANGLE_MIN) * 10) / 10.0f;
        parrotPhaseTimer = now;
        // Rychlejší rychlosti, aby byl pohyb hned vidět
        int speedRange = random(3);
        if (speedRange == 0)      { servoSpeed = (parrotTargetAngle > virtualAngle) ? random(94, 102) : random(78, 86); }
        else if (speedRange == 1) { servoSpeed = (parrotTargetAngle > virtualAngle) ? random(98, 108) : random(72, 82); }
        else                      { servoSpeed = (parrotTargetAngle > virtualAngle) ? random(102, 115) : random(65, 78); }
        servo.write(servoSpeed);
      }
      break;
    }

    case PARROT_LOOK: {
      float dist = parrotTargetAngle - virtualAngle;
      const float threshold = 3.0f;
      if (fabs(dist) <= threshold || (dist > 0 && virtualAngle >= PARROT_ANGLE_MAX) || (dist < 0 && virtualAngle <= PARROT_ANGLE_MIN)) {
        servo.write(90);
        servoSpeed = 90;
        parrotState = PARROT_IDLE;
        servoChangeTimer = now + random(300, 1200);   // 0,3–1,2 s pauza – pohyb hodně často
        break;
      }
      // Občas mírně změnit rychlost (pohyb zůstává v 30–150°)
      if (now - parrotPhaseTimer > (unsigned long)random(60, 180)) {
        parrotPhaseTimer = now;
        int dir = (parrotTargetAngle > virtualAngle) ? 1 : -1;
        if (dir > 0) servoSpeed = 90 + random(8, 22);
        else         servoSpeed = 90 - random(8, 22);
        servo.write(servoSpeed);
      }
      break;
    }

    case PARROT_DANCE: {
      const int stepMs = 120;
      if (now - parrotPhaseTimer >= (unsigned long)stepMs) {
        parrotPhaseTimer = now;
        parrotDanceStep++;
        if (parrotDanceStep >= PARROT_DANCE_STEPS) {
          servo.write(90);
          servoSpeed = 90;
          parrotState = PARROT_IDLE;
          servoChangeTimer = now + random(600, 1800);   // po tanečku krátká pauza, pak zase pohyb
          break;
        }
        // Prudké střídání doleva / doprava
        if (parrotDanceStep % 2 == 0) {
          servoSpeed = random(55, 70);
        } else {
          servoSpeed = random(110, 125);
        }
        servo.write(servoSpeed);
      }
      break;
    }
  }
}

// =============================================================================
//  EYE TRACKING - plynule podle serva, vyhlazene (zadny 1px jitter)
// =============================================================================
static float eyeSmoothX = 0, eyeSmoothY = 0;
static bool eyeSmoothInit = false;

void updateEyeTracking() {
  float rad = virtualAngle * PI / 180.0f;
  int maxX = roboEyes.getScreenConstraint_X();
  int maxY = roboEyes.getScreenConstraint_Y();

  float targetX = maxX / 2.0f + sin(rad) * (maxX / 2.0f);
  float targetY = maxY / 2.0f + cos(rad) * (maxY / 4.0f);
  if (targetX < 0) targetX = 0;
  if (targetX > maxX) targetX = (float)maxX;
  if (targetY < 0) targetY = 0;
  if (targetY > maxY) targetY = (float)maxY;

  if (!eyeSmoothInit) {
    eyeSmoothX = targetX;
    eyeSmoothY = targetY;
    eyeSmoothInit = true;
  }
  // Vyhlazeni – zadne klepani na hranicich pixelu
  eyeSmoothX += (targetX - eyeSmoothX) * 0.22f;
  eyeSmoothY += (targetY - eyeSmoothY) * 0.22f;

  roboEyes.eyeLxNext = (int)(eyeSmoothX + 0.5f);
  roboEyes.eyeLyNext = (int)(eyeSmoothY + 0.5f);
}

// =============================================================================
//  DHT22 TEMPERATURE READING
// =============================================================================
void readTemperature() {
  if (millis() < tempReadTimer + TEMP_READ_INTERVAL) return;
  tempReadTimer = millis();

  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    Serial.println(F("DHT read failed!"));
    dhtReadOk = false;
    return;
  }

  dhtReadOk = true;
  currentTemp = t;
  currentHumidity = h;

  Serial.print(F("Temp: "));
  Serial.print(t, 1);
  Serial.print(F("°C  Humidity: "));
  Serial.print(h, 1);
  Serial.println(F("%"));

  // Track significant temperature changes (for sleepy mode)
  if (abs(currentTemp - lastSignificantTemp) > 1.0) {
    lastSignificantTemp = currentTemp;
    lastTempChangeTime = millis();
    isSleepy = false;
  }
}

// =============================================================================
//  EMOTION SYSTEM - TEMPERATURE BASED
// =============================================================================
EmotionZone getZoneForTemp(float temp) {
  if (temp < 0)        return ZONE_FROZEN;
  if (temp < 15)       return ZONE_COLD;
  if (temp <= 26)      return ZONE_COMFORT;
  if (temp <= 33)      return ZONE_WARM;
  return ZONE_HOT;
}

uint16_t getColorForTemp(float temp) {
  // Smooth color transitions using temperature ranges
  if (temp < -5)       return COLOR_LIGHT_BLUE;
  if (temp < 0)        return COLOR_CYAN;
  if (temp < 10)       return COLOR_BLUE;
  if (temp < 15)       return 0x04FF;  // blue-cyan blend
  if (temp < 20)       return COLOR_GREEN;
  if (temp < 24)       return COLOR_WHITE;  // comfort = white
  if (temp < 26)       return 0xFFF0;  // warm white/yellow
  if (temp < 30)       return COLOR_YELLOW;
  if (temp < 33)       return COLOR_ORANGE;
  if (temp < 38)       return COLOR_RED;
  return COLOR_DARK_RED; // extreme heat
}

void applyEmotionZone(EmotionZone zone) {
  // Reset all effects first
  roboEyes.setHFlicker(OFF);
  roboEyes.setVFlicker(OFF);
  // pot (sweat) animace vypnuta – bez potu
  roboEyes.setSweat(OFF);

  switch (zone) {
    case ZONE_FROZEN:
      // Frozen: male oci, unaveny vyraz, bez klepani
      roboEyes.setMood(TIRED);
      roboEyes.setWidth(20, 20);
      roboEyes.setHeight(16, 16);
      roboEyes.setIdleMode(OFF);
      Serial.println(F("Emotion: FROZEN"));
      break;

    case ZONE_COLD:
      // Cold: unaveny vyraz, oci ridi servo
      roboEyes.setMood(TIRED);
      roboEyes.setWidth(28, 28);
      roboEyes.setHeight(28, 28);
      roboEyes.setIdleMode(OFF);
      Serial.println(F("Emotion: COLD"));
      break;

    case ZONE_COMFORT:
      // Comfortable: normalni oci, pohyb jen podle serva
      roboEyes.setMood(DEFAULT);
      roboEyes.setWidth(28, 28);
      roboEyes.setHeight(28, 28);
      roboEyes.setIdleMode(OFF);
      Serial.println(F("Emotion: COMFORT"));
      break;

    case ZONE_WARM:
      // Warm: curious – oci stale podle serva (bez potu)
      roboEyes.setMood(DEFAULT);
      roboEyes.setWidth(28, 28);
      roboEyes.setHeight(28, 28);
      roboEyes.setCuriosity(ON);
      roboEyes.setIdleMode(OFF);
      Serial.println(F("Emotion: WARM"));
      break;

    case ZONE_HOT:
      // HOT: cervene oci, angry vyraz
      roboEyes.setMood(ANGRY);
      roboEyes.setWidth(30, 30);
      roboEyes.setHeight(24, 24);
      roboEyes.setIdleMode(OFF);
      Serial.println(F("Emotion: HOT - ANGRY RED EYES!"));
      break;
  }
}

void updateEmotions() {
  if (!dhtReadOk) return;

  EmotionZone newZone = getZoneForTemp(currentTemp);
  uint16_t newColor = getColorForTemp(currentTemp);

  // Update eye color smoothly
  if (newColor != currentEyeColor) {
    currentEyeColor = newColor;
    roboEyes.setDisplayColors(COLOR_BLACK, currentEyeColor);
  }

  // Apply zone change if different
  if (newZone != currentZone) {
    previousZone = currentZone;
    currentZone = newZone;
    applyEmotionZone(currentZone);
    emotionChangeTimer = millis();

    // Zone change reactions (bez animaci co zpusobuji tres)
    if (newZone == ZONE_HOT && previousZone != ZONE_HOT) {
      roboEyes.blink();  // prekvapene mrknuti
    }
    if (newZone == ZONE_FROZEN && previousZone != ZONE_FROZEN) {
      roboEyes.blink();
    }
  }

  // Sleepy mode: if no significant temp change for 60 seconds in comfort zone
  if (currentZone == ZONE_COMFORT && !isSleepy) {
    if (millis() - lastTempChangeTime > 60000) {
      isSleepy = true;
      roboEyes.setMood(TIRED);
      roboEyes.setAutoblinker(ON, 2, 1); // blink more often when sleepy
      roboEyes.setIdleMode(OFF);
      roboEyes.setDisplayColors(COLOR_BLACK, 0x4208); // dim grayish
      Serial.println(F("Emotion: SLEEPY (no change for 60s)"));
    }
  }

  // Wake up from sleepy if temperature changes
  if (isSleepy && abs(currentTemp - lastSignificantTemp) > 1.0) {
    isSleepy = false;
    roboEyes.setAutoblinker(ON, 3, 2); // restore normal blink rate
    applyEmotionZone(currentZone);
    roboEyes.setDisplayColors(COLOR_BLACK, getColorForTemp(currentTemp));
    Serial.println(F("Woke up from sleepy mode!"));
  }
}

// =============================================================================
//  EASTER EGGS
// =============================================================================
void checkEasterEggs() {
  if (!dhtReadOk) return;

  // === Easter Egg: 42.0°C - The Answer to Everything ===
  if (currentTemp >= 41.5 && currentTemp <= 42.5 && !easter42Played) {
    easter42Played = true;
    easter42Phase = 1;
    easter42Timer = millis();
    Serial.println(F("EASTER EGG: 42°C - The Answer!"));
  }

  // Play 42 easter egg animation sequence
  if (easter42Phase > 0) {
    unsigned long elapsed = millis() - easter42Timer;
    switch (easter42Phase) {
      case 1: // Confused look
        roboEyes.setDisplayColors(COLOR_BLACK, COLOR_PURPLE);
        roboEyes.anim_confused();
        roboEyes.setMood(DEFAULT);
        easter42Phase = 2;
        easter42Timer = millis();
        break;
      case 2:
        if (elapsed > 1000) {
          // Cyclops mode briefly! (one big "thinking" eye)
          roboEyes.setCyclops(ON);
          roboEyes.setWidth(40, 40);
          roboEyes.setHeight(40, 40);
          roboEyes.setDisplayColors(COLOR_BLACK, COLOR_CYAN);
          easter42Phase = 3;
          easter42Timer = millis();
        }
        break;
      case 3:
        if (elapsed > 2000) {
          // Back to normal, laugh
          roboEyes.setCyclops(OFF);
          roboEyes.setWidth(28, 28);
          roboEyes.setHeight(28, 28);
          roboEyes.setMood(HAPPY);
          roboEyes.anim_laugh();
          roboEyes.setDisplayColors(COLOR_BLACK, COLOR_GREEN);
          easter42Phase = 4;
          easter42Timer = millis();
        }
        break;
      case 4:
        if (elapsed > 2000) {
          // End, restore normal state
          easter42Phase = 0;
          roboEyes.setMood(DEFAULT);
          applyEmotionZone(currentZone);
          roboEyes.setDisplayColors(COLOR_BLACK, getColorForTemp(currentTemp));
          // Allow re-trigger if temp goes away and comes back
          easter42Played = false;
        }
        break;
    }
    return; // Don't run other easter eggs during this one
  }

  // === Easter Egg: Perfect 22°C ===
  if (currentTemp >= 21.5 && currentTemp <= 22.5 && !happyDancePlayed) {
    happyDancePlayed = true;
    happyDanceTimer = millis();
    roboEyes.setMood(HAPPY);
    roboEyes.setDisplayColors(COLOR_BLACK, COLOR_GREEN);
    Serial.println(F("EASTER EGG: Perfect 22°C!"));
  }

  // Reset happy dance if temp moves away
  if ((currentTemp < 21.0 || currentTemp > 23.0) && happyDancePlayed) {
    if (millis() - happyDanceTimer > 3000) {
      happyDancePlayed = false;
      applyEmotionZone(currentZone);
      roboEyes.setDisplayColors(COLOR_BLACK, getColorForTemp(currentTemp));
    }
  }
}

// =============================================================================
//  MOUCHA – létá, oči ji sledují, pak se robot ohání (mrkne)
// =============================================================================
void updateFlyEvent() {
  unsigned long now = millis();

  if (flyPhase == 0) {
    // Létání – náhodný pohyb mouchy
    flyX += (int)random(5) - 2;
    flyY += (int)random(5) - 2;
    if (flyX < FLY_MIN_X) flyX = FLY_MIN_X;
    if (flyX > FLY_MAX_X) flyX = FLY_MAX_X;
    if (flyY < FLY_MIN_Y) flyY = FLY_MIN_Y;
    if (flyY > FLY_MAX_Y) flyY = FLY_MAX_Y;

    // Oči sledují mouchu (přepočet na pozici očí v rozsahu knihovny)
    int maxX = roboEyes.getScreenConstraint_X();
    int maxY = roboEyes.getScreenConstraint_Y();
    int tx = (flyX - SCREEN_WIDTH / 2) * maxX / (SCREEN_WIDTH / 2);
    int ty = (flyY - SCREEN_HEIGHT / 2) * maxY / (SCREEN_HEIGHT / 2);
    if (tx < 0) tx = 0;
    if (tx > maxX) tx = maxX;
    if (ty < 0) ty = 0;
    if (ty > maxY) ty = maxY;
    roboEyes.eyeLxNext = tx;
    roboEyes.eyeLyNext = ty;

    // Po 2–4 s začne ohánění
    if (now - flyPhaseTimer > (unsigned long)random(2000, 4000)) {
      flyPhase = 1;
      flyPhaseTimer = now;
      roboEyes.blink();  // mrknutí = „máchnutí“
      Serial.println(F("*moucha - ohaní se*"));
    }
    return;
  }

  if (flyPhase == 1) {
    // Krátce po mrknutí mouchu „odlétne“ (skončí event)
    if (now - flyPhaseTimer > 350) {
      flyActive = false;
      flyPhase = 0;
      flyEventTimer = now + random(20000, 40000);
    }
  }
}

void drawFlyOnCanvas() {
  // Malá moucha 2x2 px (světle šedá)
  canvas.fillRect(flyX, flyY, 2, 2, 0xAD55);  // dark gray
  canvas.drawPixel(flyX + 1, flyY, COLOR_WHITE);  // lesk
}

// =============================================================================
//  DROBNÉ ANIMACE OČÍ – občas pohled nahoru / do strany
// =============================================================================
void updateLookAround() {
  unsigned long now = millis();

  if (lookAroundActive) {
    unsigned long elapsed = now - lookAroundPhaseTimer;
    if (lookAroundPhase == 0) {
      // Pohled nahoru
      if (elapsed > 350) {
        roboEyes.setPosition(DEFAULT);
        lookAroundActive = false;
        lookAroundTimer = now + random(18000, 40000);
      }
    } else if (lookAroundPhase == 1) {
      // Pohled doleva
      if (elapsed > 400) {
        roboEyes.setPosition(DEFAULT);
        lookAroundActive = false;
        lookAroundTimer = now + random(20000, 45000);
      }
    } else if (lookAroundPhase == 2) {
      // Pohled doprava
      if (elapsed > 400) {
        roboEyes.setPosition(DEFAULT);
        lookAroundActive = false;
        lookAroundTimer = now + random(20000, 45000);
      }
    }
    return;
  }

  if (now >= lookAroundTimer && !sneezeActive && !flyActive && easter42Phase == 0) {
    if (random(100) < 35) {
      lookAroundActive = true;
      lookAroundPhaseTimer = now;
      lookAroundPhase = random(3);  // 0=N, 1=W, 2=E
      if (lookAroundPhase == 0) {
        roboEyes.setPosition(N);
      } else if (lookAroundPhase == 1) {
        roboEyes.setPosition(W);
      } else {
        roboEyes.setPosition(E);
      }
      lookAroundTimer = now + random(15000, 35000);
    } else {
      lookAroundTimer = now + random(8000, 20000);
    }
  }
}

// =============================================================================
//  RANDOM EVENTS (WINK, SNEEZE, ETC.)
// =============================================================================
void randomEvents() {
  unsigned long now = millis();

  // === Nástup mouchy (nezávisle na updateFlyEvent – jen start) ===
  if (!flyActive && now >= flyEventTimer && !sneezeActive && easter42Phase == 0) {
    if (random(100) < 28) {
      flyActive = true;
      flyPhase = 0;
      flyPhaseTimer = now;
      flyX = FLY_MIN_X + random(FLY_MAX_X - FLY_MIN_X - 4);
      flyY = FLY_MIN_Y + random(FLY_MAX_Y - FLY_MIN_Y - 4);
      flyEventTimer = now + random(25000, 50000);
    } else {
      flyEventTimer = now + random(10000, 22000);
    }
  }

  // === Random Wink ===
  if (now >= winkTimer) {
    // Random chance to wink left or right eye
    if (random(100) < 70) { // 70% chance to actually wink
      bool leftWink = random(2) == 0;
      roboEyes.blink(leftWink, !leftWink);
      Serial.println(leftWink ? F("*wink left*") : F("*wink right*"));
    }
    winkTimer = now + random(10000, 28000); // next wink in 10-28s (častěji)
  }

  // === Sneeze when humidity > 80% ===
  if (now >= sneezeTimer && !sneezeActive) {
    if (currentHumidity > 80.0 && random(100) < 40) { // 40% chance when humid
      sneezeActive = true;
      sneezePhase = 1;
      sneezePhaseTimer = now;
      Serial.println(F("*ah... ah...*"));
    }
    sneezeTimer = now + random(10000, 28000);
  }

  // Sneeze animation sequence
  if (sneezeActive) {
    unsigned long elapsed = now - sneezePhaseTimer;
    switch (sneezePhase) {
      case 1: // Eyes start closing slowly (inhale)
        roboEyes.setHeight(20, 20);
        roboEyes.setPosition(N); // eyes up
        if (elapsed > 400) {
          sneezePhase = 2;
          sneezePhaseTimer = now;
        }
        break;
      case 2: // Almost closed (building up)
        roboEyes.setHeight(10, 10);
        if (elapsed > 300) {
          sneezePhase = 3;
          sneezePhaseTimer = now;
        }
        break;
      case 3: // SNEEZE! Eyes burst open wide
        roboEyes.close();
        if (elapsed > 200) {
          sneezePhase = 4;
          sneezePhaseTimer = now;
        }
        break;
      case 4: // Big open
        roboEyes.open();
        roboEyes.setHeight(34, 34); // bigger than normal
        roboEyes.setWidth(32, 32);
        roboEyes.setPosition(S); // eyes go down with sneeze
        roboEyes.setDisplayColors(COLOR_BLACK, COLOR_YELLOW); // flash yellow
        if (elapsed > 300) {
          sneezePhase = 5;
          sneezePhaseTimer = now;
        }
        break;
      case 5: // Recovery
        roboEyes.setHeight(28, 28);
        roboEyes.setWidth(28, 28);
        roboEyes.setPosition(DEFAULT);
        roboEyes.setDisplayColors(COLOR_BLACK, getColorForTemp(currentTemp));
        sneezeActive = false;
        sneezePhase = 0;
        applyEmotionZone(currentZone);
        Serial.println(F("*ACHOO!*"));
        break;
    }
  }

  // === Random confused glance when servo changes direction rapidly ===
  // (Handled implicitly by servo speed changes + curious mode)

  // === Rare random event (1 in 250 – častěji malé překvapení) ===
  if (random(250) == 0 && !sneezeActive && easter42Phase == 0) {
    int rareEvent = random(2);
    if (rareEvent == 0) {
      uint16_t flashColors[] = {COLOR_RED, COLOR_GREEN, COLOR_BLUE, COLOR_PURPLE, COLOR_CYAN};
      roboEyes.setDisplayColors(COLOR_BLACK, flashColors[random(5)]);
    } else {
      roboEyes.blink();
    }
  }
}
