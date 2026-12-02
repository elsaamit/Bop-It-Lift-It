
#include "configurations.h"
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BNO055.h>
#include <utility/imumaths.h>
#include <ArduinoJson.h> 
#include <WebSocketsClient.h>
#include <WiFi.h>

/*
This file is the main execution of the Lift-It Game
  - it will be wirelessly integrated with an App to display the instructions.

Components:
1. ES32-s3  
2. BNO055 9-axis accelerometer
3. 2 capactative touch sensors

Start button is initation through the software
*/

// debouncing function that outputs a single "pressed" for every press
class Button {
  public:
    explicit Button(int pin) : pin(pin) {}
    void begin() {
      pinMode(pin, INPUT_PULLUP); 
    }
    bool pressed() {
      bool reading = digitalRead(pin);
      if (reading != lastReading) {
        lastReading = reading;
        changedAt = millis();
      }
      if (millis() - changedAt > 30 && reading != stable) {
        stable = reading;
        return stable == LOW; // low - pressed with pull-up
      }
      return false;
    }
  private:
    int pin;
    bool stable = HIGH, lastReading = HIGH;
    unsigned long changedAt = 0;
};
Button tareBtn(PIN_TARE);


// Global
GameState state = ST_IDLE;
CurlType target = CURL_NONE, lastDetected = CURL_NONE;
bool lastCorrect = false;
int score = 0, misses = 0, roundNum = 0;
unsigned long stateEnteredAt = 0;
unsigned long lastDraw = 0;
bool appStartRequested = false;         // set when the app's Start button is pressed
bool appEndRequested = false;
unsigned long zeroHoldStart = 0; // 0 = not holding the start position
Vec3 zeroHoldRefG = {0, 0, 0}; // gravity reading when holding handle
String zeroStatusSent = ""; // last status sent ot the app
unsigned long lastZeroSend = 0;
String feedbackLine = "";

// Rep detection/counting/verification
// when start is pressed in the app, the gravity direction is marked
// during the curl we measure how far the dumbell has rotated from the start/tared values. One rep
// is "top reached, then back to the start" movement --> this is no matter how the user holds it.

struct Rep {
  Vec3 startG = {0,0,0};
  unsigned long startedAt = 0;
  float angle = 0, maxAngle = 0, maxHandle = 0;
  int samples = 0, twoHandSamples = 0;
  bool reachTop = false;
  float startHandle = 0; // how vertical the bar was when zeroed
  unsigned long gripLostAt = 0;   // when the grip was let go (0 = holding)
};
Rep rep;

void startRep() {
  rep = Rep();
  rep.startG = imuGravity();
  rep.startHandle = imuHandleRatio();
  rep.startedAt = millis();
}

CurlType completedRep(){
  float twoHandFrac = rep.samples ? (float)rep.twoHandSamples / rep.samples : 0;
  if (twoHandFrac >= PREACHER_TOUCH_FRACTION) return CURL_PREACHER; // both sensors
  // bicept curl (palms up) - the handle stays level, rotating around its axis)
  // hammer curl (hands are perpendicular to the floor) - the handle turns vertical motion up
  if (rep.startHandle >= ZERO_VERTICAL_MIN) {
    return CURL_HAMMER;
  }
  
  if (rep.maxHandle >= HAMMER_RATIO){
    return CURL_HAMMER;
  }
  return CURL_BICEP;
}

// curl_none when rep is in progress, or the detected type when movement is finished
CurlType updateRep(){
  rep.angle = angleDeg(imuGravity(), rep.startG);  // should this compare to the imu-z direction > 
  rep.maxAngle = fmaxf(rep.maxAngle, rep.angle);
  rep.maxHandle = fmaxf(rep.maxHandle, imuHandleRatio());
  rep.samples++;
  if (bothHandsOn()) {
    rep.twoHandSamples++;
  }
  // passed the top of the curl (happens once per rep)
  if (rep.angle > TOP_ANGLE_DEG && !rep.reachTop){
    rep.reachTop = true;
    Serial.print("TOP REACHED at ");
    Serial.print(rep.angle, 0);
    Serial.println(" ** now lower it back down");
    sendRepTopReached();
  }
  if (rep.reachTop && rep.angle < BOTTOM_ANGLE_DEG){
    return completedRep();
  }
  return CURL_NONE; // if not finished
}

// GAME LOGIC

void setState(GameState s) {
  state = s;
  stateEnteredAt = millis();
  lastDraw = 0; // initialize draw, redraw the screen right away in the new state
  // broadcastStatus();   // not definded yet
}

// void tiltStartRound() {
//   targetIndex = random(NUM_TARGETS);  // a random target for each rep?
//   tiltState = TARING;
// }

void resetGame() {
  score = misses = roundNum = 0;
  target = lastDetected = CURL_NONE;
  lastCorrect = false;
  setState(ST_IDLE);
}

// when the dumbell is in the right orientation the curls will start
bool inStartOrientation(CurlType c, float handleRatio) {
  if (c == CURL_HAMMER) {
    return handleRatio >= ZERO_VERTICAL_MIN;  // close to the desired measured hammer start
  }
    return handleRatio <= ZERO_HORIZONTAL_MAX; // bicep + preacher = horizontal position
}

void nextMove() {
  roundNum++;
  CurlType previous = target;
  do {
    target = (CurlType)random(CURL_BICEP, CURL_PREACHER + 1);
  } while (target == previous);   // eliminate same move twice in a row
  lastDetected = CURL_NONE;
  // toneCue();   -- used for proceeding to next move
  zeroHoldStart = 0; // reset the zeroing hold timer
  zeroStatusSent = ""; // reset the zeroing status message sending to app
  setState(ST_WAIT_START);
  sendExerciseUpdate();
}

void startNewGame() {
  score = misses = roundNum = 0;
  target = lastDetected = CURL_NONE;
  lastCorrect = false;
  sendGameStarted();
  sendScoreUpdate();
  nextMove();
}

void goGameOver(const char* reason) {
  setState(ST_GAME_OVER);
  sendGameOver(reason);
}

// failReason is only used when no rep was detected: "timeout" or "grip_released"
void finishRep(CurlType detected, const char* failReason) {
  unsigned long responseTime = millis() - stateEnteredAt;  // time spent on the rep
  lastDetected = detected;
  lastCorrect = (detected == target);

  const char* reason;
  if (lastCorrect)                 reason = "correct";
  else if (detected == CURL_NONE)  reason = failReason;
  else                             reason = "wrong_curl";

  if (lastCorrect) {
    score++;
    feedbackLine = "Correct! +1";
  } else {
    misses++;
    if (detected == CURL_NONE && strcmp(failReason, "grip_released") == 0) {
      feedbackLine = "Keep holding the grip!";
    } else if (detected == CURL_NONE) {
      feedbackLine = "Too slow!";
    } else {
      feedbackLine = String("Missed: ") + curlAction(detected);
    }
  }
  setState(ST_FEEDBACK);
  sendUserResult(lastCorrect, responseTime, reason, detected);
  Serial.print(">>> REP RESULT: "); Serial.println(reason);
  sendScoreUpdate();
}

void setup(){
  Serial.begin(115200);
  delay(500);

  appBegin();
  String addr = appAddress();
  tareBtn.begin();  // setting up the tare pin

  i2cBusRecover();                   // unstick the I2C bus if the sensor froze
  Wire.begin(PIN_SDA, PIN_SCL);      // BNO055 9-axis
  Wire.setClock(100000);             // standard I2C speed
  Wire.setTimeOut(1000);             // give the BNO055 time to respond
  delay(700);                        // BNO055 needs ~650 ms after power-up
  // Wire1.begin(PIN_OLED_SDA, PIN_OLED_SCL);  // OLED for testing

  tareBtn.begin();
  pinMode(PIN_TOUCH, INPUT);
  pinMode(PIN_TOUCH2, INPUT);

// bno055
  // displayBegin();
  // showMessage("LIFT-IT", "Starting sensors...");
  if (!imuBegin()){
    Serial.println("ERROR - BNO055 not found, Check wiring");
    while (true) delay(1000);
  }
  // imuBegin();                       // integrated_sensors.ino

  
  // appBegin();
  // String addr = appAddress();
  // showMessage("APP Address: ", addr.c_str());
  delay(2500);
  resetGame();
}

void loop() {
  // put your main code here, to run repeatedly:
  unsigned long now = millis();
  appLoop(); // logic for game
  if (appEndRequested) {
    appEndRequested = false;
    if (state != ST_IDLE && state != ST_GAME_OVER) {
      goGameOver("user_stopped");
    }
  }

  bool draw = (now - lastDraw >= DRAW_MS);
  if (draw){
    lastDraw = now;
  }

  switch (state) {
    
    case ST_IDLE:
    // if (draw) showMessage("LIFT-IT", "Press button to start");
    // until the app is connected, the tare button acts as START
    if (appStartRequested || tareBtn.pressed()){
      appStartRequested = false;
      startNewGame();
    }
    break;

    case ST_WAIT_START:{
      // wait for the right grip AND the right handle position, held still
      static unsigned long lastZeroCheck = 0;
      if (now - lastZeroCheck < SAMPLE_MS){
        break;
      }
      lastZeroCheck = now;

      Vec3 g = imuGravity();
      bool gripped  = gripReady(target);                          // right sensor(s) held
      bool oriented = inStartOrientation(target, imuHandleRatio());
      bool ready    = gripped && oriented;

      // static unsigned long lastOrientPrint = 0;
      // if (now - lastOrientPrint > 500) {
      //   lastOrientPrint = now;
      //   Serial.print("ZERO check | target: ");  
      //   Serial.print(curlAction(target));
      //   Serial.print("  handle: ");             
            // Serial.print(imuHandleRatio(), 2);
      //   Serial.print("  hammer error: ");       
          // Serial.print(hammerStartError(), 0);
      //   Serial.print(" deg  oriented: ");       
      //Serial.println(oriented ? "YES" : "no");
      //   Serial.print(" touch1: "); Serial.println(touch1On() ? "ON" : "off");
      //   Serial.print(" touch2: "); Serial.println(touch2On() ? "ON" : "off");
      // }

      if (!ready) {
        zeroHoldStart = 0; // wrong grip or wrong position
      } else if (zeroHoldStart == 0 || angleDeg(g, zeroHoldRefG) > ZERO_STILL_DEGREE) {
        zeroHoldStart = now;  // start (or restart) the hold
        zeroHoldRefG = g;
      }

      float progress = 0;
      if (zeroHoldStart) {
        progress = min(1.0f, (float)(now - zeroHoldStart) / ZERO_STILL_MS);
      }
      const char* status = !gripped  ? "wrong_grip"
                         : !oriented ? "wrong_orientation"
                         :             "holding";

      // send to app when status changes, and progress 4 times a second
      if (zeroStatusSent != status || now - lastZeroSend >= 250) {
        sendZeroStatus(status, progress);
        zeroStatusSent = status;
        lastZeroSend = now;
      }

      // zeroed out: held long enough, or tare pressed while ready
      if ((zeroHoldStart && now - zeroHoldStart >= ZERO_STILL_MS) || (tareBtn.pressed() && ready)) {
        startRep();           // saves the position as 0
        sendZeroVerified();
        setState(ST_IN_REP);  // start the rep
      }
    break;
    }

    case ST_IN_REP: {
      static unsigned long lastSample = 0;
      static unsigned long lastProgress = 0;
      if (now - lastSample >= SAMPLE_MS) {
        lastSample = now;

        // the grip must stay held for the whole rep
        if (!gripHeld(target)) {
          if (rep.gripLostAt == 0) rep.gripLostAt = now;
          else if (now - rep.gripLostAt > GRIP_RELEASE_MS) {
            finishRep(CURL_NONE, "grip_released");
            break;
          }
        } else {
          rep.gripLostAt = 0;
        }

        CurlType detected = updateRep();
        if (detected != CURL_NONE) {
          finishRep(detected, "");
          break;
        }
        if (now - stateEnteredAt > REP_TIMEOUT_MS){
          finishRep(CURL_NONE, "timeout");
          break;
        }
      }

      // 5 times a second: show the rep in the Serial Monitor and the app
      if (now - lastProgress >= 200) {
        lastProgress = now;
        Serial.print("REP angle: ");    
        Serial.print(rep.angle, 1);
        Serial.print(" max: ");         
        Serial.print(rep.maxAngle, 1);
        Serial.print(" reachedTop: ");  
        Serial.print(rep.reachTop ? "yes" : "no");
        Serial.print(" handle: ");      
        Serial.print(imuHandleRatio(), 2);
        Serial.print(" grip: ");        
        Serial.print(touch1On() ? "1" : "-");
        Serial.println(touch2On() ? "2" : "-");
        sendRepProgress();
      }
    break;
    }
    case ST_FEEDBACK:

      if (now - stateEnteredAt > FEEDBACK_MS ) {
        if (misses >= MAX_MISSES){
          goGameOver("max_misses");
        }
        else {
          nextMove();
        }
      }
      break;  // only runs after the timer ends

      case ST_GAME_OVER:
        // if (draw) {
        //   sendGameOver(reason);
        // }
        if (appStartRequested || tareBtn.pressed()) {
          appStartRequested = false;
          startNewGame();
        }
      break;
    }
}
