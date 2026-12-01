// Pins, tuning values, and shared types
// Change pins here once instead of hunting through every file.
// #pragma once
#ifndef CONFIGURATIONS_H
#define CONFIGURATIONS_H
#include <Arduino.h>


//  Pins (ESP32-WROOM DevKit)  ---> UPDATED 10:54 AM, 11/9/26
const int PIN_TARE   = 13;  // tare (reset axis) button --> IO13
const int PIN_SDA    = 8;  // BNO055 SDA   --> IO8
const int PIN_SCL    = 9;  // BNO055 SCL   --> IO9
// const int PIN_OLED_SDA = 33; // OLED SDA     // prototyping purposes
// const int PIN_OLED_SCL = 32; // OLED SCL     // prototyping purposes
const int PIN_TOUCH  = 4;  // touch sensor #1 (IO4)
const int PIN_TOUCH2 = 5;  // touch sensor #2 (IO5)

// reps detecting (need to calibrate)
const float TOP_ANGLE_DEG           = 90.0;  // rep counts as "at the top" past this
const float BOTTOM_ANGLE_DEG        = 25.0;  // back below this = rep finished
const float HAMMER_RATIO            = 0.7;   // handle this vertical = hammer curl
const float PREACHER_TOUCH_FRACTION = 0.6;   // both hands on for 60% of the rep = preacher

//  Timing of the Game
const unsigned long SETTLE_MS      = 3000;  // the wait in WAIT_START ebfore auto-tare
const unsigned long REP_TIMEOUT_MS = 12000;
const unsigned long FEEDBACK_MS    = 3000;  // how long the screen stays on
const unsigned long SAMPLE_MS      = 30;   // 100 Hz sensor loop (BNO055 fusion rate)
const unsigned long DRAW_MS         =  30; //  refresh rate
const int MAX_MISSES = 3;

// CONNECTION TO OTA - wireless upload (12/1)
// const char* const OTA_HOST = "ESP32-LIFT-IT";
// const char* const OTA_PASS = "liftit-ota"; // arduino ide asks for this when uploading

// const char* const WIFI_SSID = "Sira’s iPhone Pro";  // mobile(maximize compatability) OR mobile hotspot on laptop to configure to 
const char* const WIFI_SSID = "Sira\xE2\x80\x99s iPhone Pro";
const char* const WIFI_PASS = "LiftIt-HotSpot"; //password has to be 8+ characters
const char* const WS_HOST = "172.20.10.3";  // hotspot ipaddress 
const uint16_t WS_PORT = 8081;   // matches the port in websocket.js

// Zero - Out the dumbell functions
const float ZERO_HORIZONTAL_MAX = 0.35;   // handle is horizontal (at or below this)
const float ZERO_VERTICAL_MIN = 0.75;  // handle needs to be at orabove this vertically
const float ZERO_STILL_DEGREE = 4.0;  // allows wobble while holding, not perfect
const unsigned long ZERO_STILL_MS = 1000;  // hold still for this long to tare the axis

// bicep & hammer: hold touch sensor 1 only | preacher: hold both sensors
const bool TOUCH_ACTIVE_HIGH = true;          //read HIGH when touched
const unsigned long GRIP_RELEASE_MS = 500;    // letting go longer than this during a rep = miss

//  Shared types 
enum CurlType  { CURL_NONE, CURL_BICEP, CURL_HAMMER, CURL_PREACHER };
enum GameState { ST_IDLE, ST_WAIT_START, ST_IN_REP, ST_FEEDBACK, ST_GAME_OVER };

inline const char* curlAction(CurlType c) {
  switch (c) {    // updated to match web app naming structure
    case CURL_BICEP:    return "bicep";
    case CURL_HAMMER:   return "hammer";
    case CURL_PREACHER: return "preacher";
    default:            return "none";
  }
}

// the text shown in the app for each move
inline const char* curlPrompt(CurlType c) {
  switch (c) {
    case CURL_BICEP:    return "Bicep curl!";
    case CURL_HAMMER:   return "Hammer curl!";
    case CURL_PREACHER: return "Preacher curl!";
    default:            return "";
  }
}
// future note: only zero out in the first move?
// starting position of each curl must be zeroed
inline const char* requiredOrientation(CurlType c) {
  return (c == CURL_HAMMER) ? "vertical" : "horizontal";
}

// which grip each curl needs ("one" = sensor 1 only, "both" = sensors 1 and 2)
inline const char* requiredGrip(CurlType c) {
  return (c == CURL_PREACHER) ? "both" : "one";
}

inline const char* stateName(GameState s) {
  switch (s) {
    case ST_IDLE:       return "IDLE";
    case ST_WAIT_START: return "WAIT_START"; // duplicate? (look at integrated_sensors.ino to match web app structure)
    case ST_IN_REP:     return "IN_REP";
    case ST_FEEDBACK:   return "FEEDBACK";
    case ST_GAME_OVER:  return "GAME_OVER";
  }
  return "UNKNOWN";
}

struct Vec3 { 
  float x, y, z; 
};

inline float mag(const Vec3& v) { 
  return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); 
  }

// Angle between two vectors in degrees (0 if either is ~zero)
inline float angleDeg(const Vec3& a, const Vec3& b) {
  float ma = mag(a), mb = mag(b);
  if (ma < 0.1f || mb < 0.1f){
    return 0;
  } 
  float c = (a.x * b.x + a.y * b.y + a.z * b.z) / (ma * mb);
  c = constrain(c, -1.0f, 1.0f);
  return acosf(c) * 180.0f / PI;
}

const Vec3 HAMMER_START_G = { 0.00f, 9.69f, -1.45f };
const float HAMMER_START_TOL_DEG = 5.0f; // tolerance for correct position

#endif // configurations_h