/*
  integrated_sensors.ino
  Sensor + screen helpers for the Lift-It game.
  
*/
#include "configurations.h"
#include <Wire.h>
#include <Adafruit_GFX.h> 
#include <Adafruit_SSD1306.h>
// #include <ArduinoOTA.h> // for wireless upload (12/1)


//  BNO055 direct connection not using adafruit

uint8_t imuAddr = 0;                 // 0x29, imuBegin()
Vec3 lastGravity = { 0, 0, 0 };      // last good gravity reading
unsigned long imuFailedReads = 0;    // how many reads have failed (for debugging)

//  sensor axis runs along the dumbbell handle: 0 = x, 1 = y, 2 = z.
// hammer - vertical.
const int HANDLE_AXIS = 1; // figure out how to make it for hammer

// void otaBegin() {
//   ArduinoOTA.setHostname(OTA_HOST);
//   ArduinoOTA.setPassword(OTA_PASS);
//   ArduinoOTA.onStart([]() { Serial.println("OTA: upload starting"); });
//   ArduinoOTA.onEnd([]() { Serial.println("\nOTA: done, restarting"); });
//   ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
//     Serial.printf("OTA: %u%%\r", done * 100 / total);
//   });
//   ArduinoOTA.onError([](ota_error_t error) { Serial.printf("OTA: error[%u]: ", error); });
//   ArduinoOTA.begin();
//   Serial.print("OTA ready as "); Serial.println(OTA_HOST);
// }

bool imuReadBytes(uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(imuAddr);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(imuAddr, n) != n) return false;
  for (int i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

bool imuWriteByte(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(imuAddr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// Frees the I2C bus if the sensor was left holding SDA low (e.g. after an upload/reset).
// Call BEFORE Wire.begin().
void i2cBusRecover() {
  pinMode(PIN_SDA, INPUT_PULLUP);
  pinMode(PIN_SCL, OUTPUT);
  for (int i = 0; i < 9 && digitalRead(PIN_SDA) == LOW; i++) {
    digitalWrite(PIN_SCL, LOW);  delayMicroseconds(5);
    digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5);
  }
  pinMode(PIN_SDA, OUTPUT);
  digitalWrite(PIN_SDA, LOW);  delayMicroseconds(5);
  digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5);
  digitalWrite(PIN_SDA, HIGH); delayMicroseconds(5);
  pinMode(PIN_SDA, INPUT);
  pinMode(PIN_SCL, INPUT);
}

bool imuBegin() {
  // find the sensor at 0x29
  uint8_t id = 0;
  const uint8_t addrs[] = { 0x29, 0x28 };
  for (int attempt = 0; attempt < 5 && id != 0xA0; attempt++) {
    for (uint8_t a : addrs) {
      imuAddr = a;
      if (imuReadBytes(0x00, &id, 1) && id == 0xA0) break;
      id = 0;
    }
    if (id != 0xA0) delay(200);
  }
  if (id != 0xA0) {
    Serial.println("BNO055 not found! Check wiring.");
    return false;
  }

  //
  bool ok = imuWriteByte(0x3D, 0x00);   // config mode first
  delay(25);
  ok = ok && imuWriteByte(0x3D, 0x0C);  //  fusion mode
  delay(50);
  if (!ok) {
    Serial.println("BNO055 found but couldn't start fusion mode (connection dropped)");
    return false;
  }

  // wait up to 3 s for gravity to be ready (-9.8)
  unsigned long t0 = millis();
  while (millis() - t0 < 3000) {
    if (mag(imuGravity()) > 9.0f) break;
    delay(50);
  }

  Serial.print("BNO055 ready at 0x");
  Serial.println(imuAddr, HEX);
  return true;
}

// Gravity direction in m/s^2. If a read fails, the last good value is kept
// 
Vec3 imuGravity() {
  uint8_t b[6];
  if (!imuReadBytes(0x2E, b, 6)) {   // gravity data registers
    imuFailedReads++;
    return lastGravity;
  }
  Vec3 g = {
    (int16_t)(b[0] | (b[1] << 8)) / 100.0f,
    (int16_t)(b[2] | (b[3] << 8)) / 100.0f,
    (int16_t)(b[4] | (b[5] << 8)) / 100.0f
  };
  if (mag(g) > 0.5f) lastGravity = g;   // ignore all-zero readings
  return lastGravity;
}

// 0 = handle horizontal, 1 = handle vertical.
// Uses the most recent gravity reading
float imuHandleRatio() {
  Vec3 g = lastGravity;
  float m = mag(g);
  if (m < 0.1f) return 0;
  float along = (HANDLE_AXIS == 0) ? g.x : (HANDLE_AXIS == 1) ? g.y : g.z;
  return fabs(along) / m;
}

float hammerStartError() {
  return angleDeg(lastGravity, HAMMER_START_G);
}

//  touch sensors 

bool touch1On() { return digitalRead(PIN_TOUCH)  == (TOUCH_ACTIVE_HIGH ? HIGH : LOW); }
bool touch2On() { return digitalRead(PIN_TOUCH2) == (TOUCH_ACTIVE_HIGH ? HIGH : LOW); }

bool bothHandsOn() {
  return touch1On() && touch2On();
}

// Exact grip needed to ZERO: bicep/hammer = sensor 1 only, preacher = both
bool gripReady(CurlType c) {
  if (c == CURL_PREACHER) return touch1On() && touch2On();
  return touch1On() && !touch2On();
}

// Grip that must stay held DURING the rep: sensor 1 always, sensor 2 too for preacher
bool gripHeld(CurlType c) {
  if (c == CURL_PREACHER) return touch1On() && touch2On();
  return touch1On();
}

// Sounds (Josh's voice??)

// void toneSuccess() { Serial.println(">>> SUCCESS"); }
// void toneFail()    { Serial.println(">>> FAIL"); }

///////////////////////// WEB APP INTEGRATION /////////////////////////////////////////////
// Message format matches the app team's test server (server.cjs) and control.js

WebSocketsClient WebSockets;
const bool APP_DEBUG = true;    // prints app messages to the Serial Monitor

// Same state names the test server sends in status_update
const char* appGameState() {
  switch (state) {
    case ST_IDLE:       return "ST_IDLE";
    case ST_WAIT_START: return "ST_WAIT_START";
    case ST_IN_REP:     return "ST_IN_REP";
    case ST_FEEDBACK:   return "ST_FEEDBACK";
    case ST_GAME_OVER:  return "ST_GAME_OVER";
  }
  return "ST_IDLE";
}

String appAddress() {
  // IPAddress ip = WIFI_USE_AP ? WiFi.softAPIP() : WiFi.localIP();
  // return "ws://" + ip.toString() + ":" + String(WS_PORT);
  return "ws://" + String(WS_HOST) + ":" + String(WS_PORT);
}

// Send to every connected app
void sendJson(JsonDocument& doc) {
  doc["version"] = 1;
  String out;
  serializeJson(doc, out);
  WebSockets.sendTXT(out);
  if (APP_DEBUG) { Serial.print("APP <-- "); Serial.println(out); }
}

// Reply to a start_game / stop_game request
void sendMessageResult(const String& requestId, bool success, const char* message) {
  JsonDocument doc;
  doc["type"] = "sent_message_result";
  doc["request_id"] = requestId;
  doc["success"] = success;
  doc["message"] = message;
  sendJson(doc);
}

void sendGameStarted() {
  JsonDocument doc;
  doc["type"] = "game_started";
  doc["game_id"] = "liftit";
  doc["score"] = score;
  sendJson(doc);
}

void sendExerciseUpdate() {
  JsonDocument doc;
  doc["type"] = "exercise_update";
  doc["exercise_id"] = roundNum;
  doc["curl_type"] = curlAction(target);
  doc["text"] = curlPrompt(target);
  doc["time_limit"] = REP_TIMEOUT_MS;
  sendJson(doc);
}

void sendUserResult(bool success, unsigned long responseTime, const char* reason, CurlType detected) {
  JsonDocument doc;
  doc["type"] = "user_result";
  doc["exercise_id"] = roundNum;
  doc["success"] = success;
  doc["response_time"] = responseTime;      // milliseconds
  doc["reason"] = reason;                   // "correct", "wrong_curl", "timeout", "grip_released"
  doc["detected"] = curlAction(detected);   // which curl the ESP32 saw - "none" if no rep
  sendJson(doc);
}

void sendScoreUpdate() {
  JsonDocument doc;
  doc["type"] = "score_update";
  doc["score"] = score;
  sendJson(doc);
}

void sendZeroStatus(const char* status, float progress) {
  JsonDocument doc;
  doc["type"] = "zero_status";
  doc["exercise_id"] = roundNum;
  doc["status"] = status;      // "wrong_orientation" or "holding"
  doc["required_orientation"] = requiredOrientation(target);
  doc["progress"] = progress;    // 0-1
  sendJson(doc);
}

void sendZeroVerified() {
  JsonDocument doc;
  doc["type"] = "zero_verified";
  doc["exercise_id"] = roundNum;
  doc["required_orientation"] = requiredOrientation(target);
  sendJson(doc);
}

void sendRepProgress() {
  JsonDocument doc;
  doc["type"] = "rep_progress";
  doc["exercise_id"] = roundNum;
  doc["angle"] = (int)rep.angle;      // degrees from the zeroed position
  doc["max_angle"] = (int)rep.maxAngle;   // highest angle so far this rep
  doc["reached_top"] = rep.reachTop;        // true once past TOP_ANGLE_DEG
  doc["top_angle"] = (int)TOP_ANGLE_DEG;  // angle needed to count as the top
  doc["grip_ok"] = gripHeld(target);      // still holding the right sensor(s)
  sendJson(doc);
}

// Sent once, the moment the curl passes TOP_ANGLE_DEG
void sendRepTopReached() {
  JsonDocument doc;
  doc["type"] = "rep_top_reached";
  doc["exercise_id"] = roundNum;
  doc["angle"] = (int)rep.angle;
  sendJson(doc);
}


void sendGameOver(const char* reason) {
  JsonDocument doc;
  doc["type"] = "game_over";
  doc["final_score"] = score;
  doc["reason"] = reason;   // "user_stopped" or "max_misses"
  sendJson(doc);
}

void sendStatus() {
  JsonDocument doc;
  doc["type"] = "status_update";
  doc["game_state"] = appGameState();
  doc["score"] = score;
  if (state != ST_IDLE && state != ST_GAME_OVER && target != CURL_NONE) {
    doc["exercise"]["exercise_id"] = roundNum;
    doc["exercise"]["curl_type"] = curlAction(target);
    doc["exercise"]["text"] = curlPrompt(target);
    doc["exercise"]["time_limit"] = REP_TIMEOUT_MS;
  } else {
    doc["exercise"] = nullptr;
  }
  sendJson(doc);
}

void onWsEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED: {
      Serial.println("App connected");
      JsonDocument hello; // send a hello message to the app
      hello["type"] = "hello";
      hello["role"] = "esp32";
      sendJson(hello);
      sendStatus();
      break;
    }

    case WStype_DISCONNECTED:
      Serial.print("Can't reach server at: ");
      Serial.print(appAddress());
      Serial.print(" | WiFi: ");
      Serial.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("NOT connected")); 
      // Serial.println("App disconnected");
      break;

    case WStype_TEXT: {
      JsonDocument doc;
      if (deserializeJson(doc, payload, length)) {
        Serial.println("App sent invalid JSON");
        return;
      }
      String msgType   = doc["type"] | "";
      String requestId = doc["request_id"] | "";
      if (APP_DEBUG) {
        Serial.print("APP --> "); Serial.println(msgType); 
      }

      bool gameRunning = (state != ST_IDLE && state != ST_GAME_OVER);

      if (msgType == "start_game") {
        if (gameRunning) {
          sendMessageResult(requestId, false, "Game already running.");
        } else {
          appStartRequested = true;
          sendMessageResult(requestId, true, "Game started.");
        }
      }
      else if (msgType == "stop_game" || msgType == "end_game") {
        if (gameRunning) {
          appEndRequested = true;
          sendMessageResult(requestId, true, "Game stopped");
        } else {
          sendMessageResult(requestId, false, "No game running.");
        }
      }
      else if (msgType == "get_status") {
        sendStatus();
      }
      else {
        sendMessageResult(requestId, false, "Unknown message type.");
      }
      break;
    }

    default:
      break;
  }
}
// wifi latency is too large and slow
// use websocket/hotspot
void appBegin() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Connecting to Wifi \"");
  Serial.print(WIFI_SSID);
  Serial.print("\"");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED){
    Serial.print("WiFi connected, ESP32 IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi not connected yet");
  }

  WebSockets.begin(WS_HOST, WS_PORT, "/");
  WebSockets.onEvent(onWsEvent);
  WebSockets.setReconnectInterval(200); // retry every 2 seconds if the server isnt up
  WebSockets.enableHeartbeat(15000, 3000, 2);
  Serial.print("Server: ");
  Serial.println(appAddress());
}
void appLoop() {
  WebSockets.loop();
}