
// ============================================================
// IRON ROBI v7.0.1 — Single File Edition (Compile Fixed)
// ESP32-S3 N16R8
// ============================================================
// ★★★ فقط این بخش را با مقادیر خودتان عوض کنید ★★★
// ============================================================

#define SECRET_WIFI_SSID     "WiFi-Robot"
#define SECRET_WIFI_PASS     "12345678"
#define SECRET_AVALAI_KEY    "aa-dash_21MDZM7cFcLLXNbCGM7HQGJDfZm1quv3jfivELIaLocEpuJI"
#define SECRET_RUBIKA_TOKEN  "DBBJFC0VKVKHVAVOXYBHEUHPLJFNYAOHEVMIZAGNCQSZKYNFVRPNIOCWVHBCJBOW"
#define SECRET_RUBIKA_CHAT   "b0B2JfB0BWpy0a126089dee3a96cce57"
#define SECRET_RUBIKA_SENDER "u0B2JfB090084652d45d18b30d9e4160"
#define SECRET_WEB_USER      "robi"
#define SECRET_WEB_PASS      "VoTeVW-97UBaURLt_xrkhuBK"
#define SECRET_API_TOKEN     "robi-api-2024-secret"

#define GITHUB_TOKEN  ""
#define GITHUB_REPO   "sarmafarin88/iron-robi-firmware"
#define GITHUB_BRANCH "main"

// ============================================================
// ★★★ پایان بخش CONFIG — از اینجا به بعد را دست نزنید ★★★
// ============================================================

#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <LittleFS.h>
#include <FS.h>
#include <Adafruit_NeoPixel.h>
#include <Preferences.h>
#include <Audio.h>
#include <Update.h>

const char* AVALAI_HOST = "api.avalai.ir";
const char* CHAT_PATH   = "/v1/chat/completions";
const char* TTS_PATH    = "/v1/audio/speech";
const char* STT_PATH    = "/v1/audio/transcriptions";
const char* CHAT_MODEL  = "gpt-6.2-sol";
const char* TTS_MODEL   = "gemini-3.8-flash-tts";
const char* STT_MODEL   = "whisper-1";
const char* TTS_VOICE   = "Charon";
const char* TTS_LANGUAGE = "fa-IR";

#define ROBI_VERSION "7.0.1"

#define I2S_BCLK 16
#define I2S_LRC  15
#define I2S_DOUT 17
#define OLED_SCK 9
#define OLED_MOSI 8
#define OLED_RST 4
#define OLED_DC 5
#define OLED_CS 6
#define RGB_LED_PIN 48
#define NUM_LEDS 1
#define PIN_SR04_TRIG 2
#define PIN_SR04_ECHO 3
#define PIN_BUZZER 47
#define PIN_RELAY 40
#define PIN_LDR 1
#define PIN_MQ2 10
#define PIN_PIR 7
#define I2C_SDA 14
#define I2C_SCL 21
#define SPI_CS 11
#define SPI_MOSI 12
#define SPI_CLK 13
#define SPI_MISO 38

// ===== HISTORY BUFFER =====
#define MAX_CHAT_HISTORY 8
String chatHistoryRole[MAX_CHAT_HISTORY];
String chatHistoryContent[MAX_CHAT_HISTORY];
int chatHistoryCount = 0;

void addChatHistory(String role, String content) {
  content.trim();
  if (content.length() == 0) return;
  if (content.length() > 1000) content = content.substring(0, 1000);
  if (chatHistoryCount < MAX_CHAT_HISTORY) {
    chatHistoryRole[chatHistoryCount] = role;
    chatHistoryContent[chatHistoryCount] = content;
    chatHistoryCount++;
  } else {
    for (int i = 0; i < MAX_CHAT_HISTORY - 1; i++) {
      chatHistoryRole[i] = chatHistoryRole[i + 1];
      chatHistoryContent[i] = chatHistoryContent[i + 1];
    }
    chatHistoryRole[MAX_CHAT_HISTORY - 1] = role;
    chatHistoryContent[MAX_CHAT_HISTORY - 1] = content;
  }
}

void clearChatHistory() { chatHistoryCount = 0; }

// ===== STATE =====
struct BoardState {
  int ledR = 0, ledG = 0, ledB = 0;
  bool relayOn = false;
  int faceMood = 0;
  bool silentMode = false;
  float lastDistance = -1;
  int lastLight = -1;
  int lastGas = -1;
  bool lastMotion = false;
  String oledText = "";
  String i2cDevices = "";
  uint8_t pinMode[48] = {0};
  uint8_t pinValue[48] = {0};
  bool pinUsed[48] = {false};
  String pinLabel[48];
} board;

Audio audio;
U8G2_SSD1309_128X64_NONAME0_F_4W_SW_SPI oled(U8G2_R0, OLED_SCK, OLED_MOSI, OLED_CS, OLED_DC, OLED_RST);
Adafruit_NeoPixel rgbLed(NUM_LEDS, RGB_LED_PIN, NEO_GRB + NEO_KHZ800);
WebServer server(80);
Preferences prefs;

int eyeX = 64, eyeY = 24, pupilX = 0, pupilY = 0;
bool isBlinking = false;
volatile bool isSpeaking = false;
int currentFaceMood = 0;
unsigned long lastEyeMove = 0, lastBlink = 0;
volatile bool ttsBusy = false;
TaskHandle_t ttsTaskHandle = NULL;
portMUX_TYPE ttsMux = portMUX_INITIALIZER_UNLOCKED;
bool showTextOnOLED = false;
String oledTextToShow = "";
bool oledManualMode = false;
SemaphoreHandle_t oledMux = NULL, audioMux = NULL, aiMux = NULL, i2cMux = NULL;
volatile bool isSilentMode = false;
volatile bool isPlayingFile = false;
bool sttUploadError = false, uploadError = false;

String rubikaOffsetId = "";
bool rubikaInitialized = false;
String recentIds[32];
uint8_t recentIndex = 0, recentCount = 0;
unsigned long lastRubikaCheck = 0;
const unsigned long RUBIKA_INTERVAL = 3000;

bool rubikaOffsetDirty = false;
unsigned long lastRubikaOffsetSave = 0;

struct Reminder {
  bool active = false;
  unsigned long triggerTime = 0;
  String message;
  String chatId;
  int repeatCount = 0;
};
const int MAX_REMINDERS = 10;
Reminder reminders[MAX_REMINDERS];
bool isSecurityMode = false;
unsigned long lastSecurityAlert = 0;
const unsigned long SECURITY_COOLDOWN = 60000;
unsigned long lastSecurityCheck = 0;
const unsigned long SECURITY_INTERVAL = 200;

#define MAX_VARIABLES 60
float vars[MAX_VARIABLES];
String varNames[MAX_VARIABLES];
int varCount = 0;

// ★★★ FIX: LineInfo moved BEFORE executeBlock ★★★
struct LineInfo {
  String text;
  int indent;
};

// ★★★ FIX: FlowSignal defined early ★★★
struct FlowSignal { int type; };
FlowSignal pendingFlow = {0};

int mouthFrame = 0;
unsigned long lastMouthFrame = 0;

volatile bool otaInProgress = false;
unsigned long lastOtaCheck = 0;
const unsigned long OTA_INTERVAL = 300000;
volatile bool otaTaskRunning = false;

// ===== FORWARD DECLARATIONS (fix compile order) =====
void executeBlock(LineInfo* lines, int startIdx, int endIdx, int depth);
void executeSingleLine(String line);
void executePythonCode(String code);
bool evalCondition(String cond);
String extractCode(String response);
String extractTextReply(String response);
String askAI(JsonArray history, String imageBase64);
bool otaCheckAndUpdate(bool force);
void otaTask(void* p);
bool startOtaTask(bool force);
void ttsTask(void* p);
bool startTTSTask(String text);
void processOta();
void checkRubikaMessages();
void processReminders();
void processSecurity();
void flushRubikaOffset();
void updateFace();
void drawFace();

// ===== VARIABLES =====
int findVariable(String name) {
  name.trim();
  for (int i = 0; i < varCount; i++) if (varNames[i] == name) return i;
  return -1;
}
float getVariable(String name) {
  int i = findVariable(name);
  return i >= 0 ? vars[i] : name.toFloat();
}
void setVariable(String name, float value) {
  name.trim(); if (name.length() == 0) return;
  int i = findVariable(name);
  if (i >= 0) { vars[i] = value; return; }
  if (varCount < MAX_VARIABLES) { varNames[varCount] = name; vars[varCount] = value; varCount++; }
}

// ===== EXPRESSION PARSER =====
class ExpressionParser {
public:
  String input; int pos;
  ExpressionParser(String t) { input = t; input.replace(" ", ""); pos = 0; }
  float number() {
    if (pos >= input.length()) return 0;
    if (input[pos] == '(') { pos++; float v = expression(); if (pos < input.length() && input[pos] == ')') pos++; return v; }
    if (input[pos] == '-') { pos++; return -number(); }
    if (isDigit(input[pos]) || input[pos] == '.') {
      int s = pos;
      while (pos < input.length() && (isDigit(input[pos]) || input[pos] == '.')) pos++;
      return input.substring(s, pos).toFloat();
    }
    if (isAlpha(input[pos]) || input[pos] == '_') {
      int s = pos;
      while (pos < input.length() && (isAlphaNumeric(input[pos]) || input[pos] == '_')) pos++;
      String name = input.substring(s, pos);
      if (name == "sin") { float a = number(); return sin(a); }
      if (name == "cos") { float a = number(); return cos(a); }
      if (name == "tan") { float a = number(); return tan(a); }
      if (name == "sqrt") { float a = number(); return sqrt(max(0.0f, a)); }
      if (name == "abs") { float a = number(); return fabs(a); }
      if (name == "min") { float a = number(); float b = number(); return min(a, b); }
      if (name == "max") { float a = number(); float b = number(); return max(a, b); }
      if (name == "pi") return 3.14159265f;
      return getVariable(name);
    }
    return 0;
  }
  float term() {
    float v = number();
    while (pos < input.length()) {
      char op = input[pos]; if (op != '*' && op != '/') break;
      pos++; float r = number();
      if (op == '*') v *= r; else if (r != 0) v /= r; else v = 0;
    }
    return v;
  }
  float expression() {
    float v = term();
    while (pos < input.length()) {
      char op = input[pos]; if (op != '+' && op != '-') break;
      pos++; float r = term();
      if (op == '+') v += r; else v -= r;
    }
    return v;
  }
  float evaluate() { return expression(); }
};
float evalExpression(String e) { ExpressionParser p(e); return p.evaluate(); }

// ===== ARGUMENT PARSER =====
String getArgument(String line, int index) {
  int start = line.indexOf('(') + 1;
  int end = line.lastIndexOf(')');
  if (start <= 0 || end <= start) return "";
  String args = line.substring(start, end);
  int count = 0, last = 0, depth = 0;
  bool inQuote = false; char quoteChar = 0;
  for (int i = 0; i <= (int)args.length(); i++) {
    if (i < (int)args.length()) {
      char c = args[i];
      if ((c == '"' || c == '\'') && (i == 0 || args[i-1] != '\\')) {
        if (!inQuote) { inQuote = true; quoteChar = c; }
        else if (quoteChar == c) inQuote = false;
      }
      if (!inQuote) { if (c == '(') depth++; if (c == ')') depth--; }
    }
    if (i == (int)args.length() || (args[i] == ',' && depth == 0 && !inQuote)) {
      if (count == index) { String r = args.substring(last, i); r.trim(); return r; }
      count++; last = i + 1;
    }
  }
  return "";
}

// ===== OLED =====
void oledClear() {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = true;
  oled.clearBuffer();
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
  board.oledText = "";
}
void oledFill(int color) {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = true;
  oled.clearBuffer();
  if (color != 0) oled.drawBox(0, 0, 128, 64);
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
  board.oledText = "";
}
void oledPixelFast(int x, int y, int color) {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  if (x < 0 || x > 127 || y < 0 || y > 63) { xSemaphoreGive(oledMux); return; }
  oledManualMode = true;
  oled.setDrawColor(color ? 1 : 0);
  oled.drawPixel(x, y);
  xSemaphoreGive(oledMux);
}
void oledText(String text) {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = true;
  oled.clearBuffer();
  oled.setDrawColor(1);
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawUTF8(5, 25, text.c_str());
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
  board.oledText = text;
}
void oledLine(int x1, int y1, int x2, int y2) {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = true;
  oled.setDrawColor(1);
  oled.drawLine(x1, y1, x2, y2);
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
}
void oledRect(int x, int y, int w, int h, int filled) {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = true;
  oled.setDrawColor(1);
  if (filled) oled.drawBox(x, y, w, h); else oled.drawFrame(x, y, w, h);
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
}
void oledCircle(int x, int y, int r, int filled) {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = true;
  oled.setDrawColor(1);
  if (filled) oled.drawDisc(x, y, r); else oled.drawCircle(x, y, r);
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
}
void oledUpdate() {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
}
void oledInvert(int inv) {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = true;
  if (inv) oled.drawBox(0, 0, 128, 64); else oled.clearBuffer();
  oled.sendBuffer();
  xSemaphoreGive(oledMux);
}
void oledResumeFace() {
  if (!oledMux || xSemaphoreTake(oledMux, pdMS_TO_TICKS(500)) != pdTRUE) return;
  oledManualMode = false;
  xSemaphoreGive(oledMux);
  showTextOnOLED = false;
}

// ===== ALLOWED FUNCTIONS =====
bool isAllowedFunction(String funcName) {
  static const char* allowed[] = {
    "digital_write", "digital_read", "analog_write", "analog_read",
    "pin_mode", "set_led", "clear_led", "beep", "play_wave",
    "relay_on", "relay_off", "relay_toggle", "read_distance",
    "read_light", "read_gas", "read_motion", "write_oled",
    "clear_oled", "silent_mode", "delay", "print", "play_soroud",
    "set_face", "i2c_scan", "i2c_write_byte", "i2c_read_byte",
    "spi_transfer", "uart_send", "play_tts", "test_audio",
    "oled_fill", "oled_clear", "oled_pixel", "oled_line", "oled_rect",
    "oled_circle", "oled_update", "oled_invert", "oled_text", "oled_resume"
  };
  for (const char* a : allowed) if (funcName == a) return true;
  return false;
}

String getBoardStateSummary() {
  String s;
  s.reserve(512);
  s += "\n=== وضعیت زنده برد ===\n";
  s += "LED: RGB(" + String(board.ledR) + "," + String(board.ledG) + "," + String(board.ledB) + ")\n";
  s += "رله: " + String(board.relayOn ? "روشن" : "خاموش") + "\n";
  s += "چهره: " + String(board.faceMood) + "\n";
  s += "OLED mode: " + String(oledManualMode ? "manual" : "face") + "\n";
  if (board.lastDistance >= 0) s += "فاصله: " + String(board.lastDistance, 1) + " cm\n";
  if (board.lastLight >= 0) s += "نور: " + String(board.lastLight) + "\n";
  if (board.lastGas >= 0) s += "گاز: " + String(board.lastGas) + "\n";
  s += "حرکت: " + String(board.lastMotion ? "بله" : "خیر") + "\n";
  if (board.i2cDevices.length() > 0) s += "I2C: " + board.i2cDevices + "\n";
  s += "=== پایان ===\n";
  return s;
}

// ===== HARDWARE =====
void digital_write(int pin, int value) {
  if (pin < 0 || pin > 47) return;
  pinMode(pin, OUTPUT); digitalWrite(pin, value ? HIGH : LOW);
  board.pinValue[pin] = value ? 1 : 0;
  if (pin == PIN_RELAY) board.relayOn = (value != 0);
  if (!board.pinUsed[pin]) { board.pinUsed[pin] = true; board.pinMode[pin] = 1; board.pinLabel[pin] = "خروجی"; }
}
int digital_read(int pin) {
  if (pin < 0 || pin > 47) return 0;
  pinMode(pin, INPUT); int v = digitalRead(pin);
  board.pinValue[pin] = v; return v;
}
void analog_write(int pin, int value) {
  if (pin < 0 || pin > 47) return;
  pinMode(pin, OUTPUT); analogWrite(pin, constrain(value, 0, 255));
  board.pinValue[pin] = constrain(value, 0, 255);
}
int analog_read(int pin) {
  if (pin < 0 || pin > 47) return 0;
  int v = analogRead(pin); board.pinValue[pin] = v; return v;
}
void pin_mode(int pin, int mode) {
  if (pin < 0 || pin > 47) return;
  pinMode(pin, mode);
}

String i2c_scan() {
  if (!i2cMux || xSemaphoreTake(i2cMux, pdMS_TO_TICKS(500)) != pdTRUE) return "";
  String result = "";
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) result += "0x" + String(addr, HEX) + " ";
  }
  xSemaphoreGive(i2cMux);
  result.trim(); board.i2cDevices = result; return result;
}
int i2c_write_byte(uint8_t addr, uint8_t reg, uint8_t val) {
  if (!i2cMux || xSemaphoreTake(i2cMux, pdMS_TO_TICKS(500)) != pdTRUE) return -1;
  Wire.beginTransmission(addr); Wire.write(reg); Wire.write(val);
  int r = Wire.endTransmission(); xSemaphoreGive(i2cMux); return r;
}
int i2c_read_byte(uint8_t addr, uint8_t reg) {
  if (!i2cMux || xSemaphoreTake(i2cMux, pdMS_TO_TICKS(500)) != pdTRUE) return -1;
  Wire.beginTransmission(addr); Wire.write(reg); Wire.endTransmission(false);
  Wire.requestFrom(addr, (uint8_t)1);
  int val = Wire.available() ? Wire.read() : -1;
  xSemaphoreGive(i2cMux); return val;
}
uint8_t spi_transfer(uint8_t cs, uint8_t data) {
  digitalWrite(cs, LOW); uint8_t r = SPI.transfer(data); digitalWrite(cs, HIGH); return r;
}
void uart_send(int txPin, String data) {
  Serial2.begin(9600, SERIAL_8N1, -1, txPin);
  Serial2.print(data); Serial2.flush(); Serial2.end();
}

float read_distance() {
  digitalWrite(PIN_SR04_TRIG, LOW); delayMicroseconds(2);
  digitalWrite(PIN_SR04_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(PIN_SR04_TRIG, LOW);
  long d = pulseIn(PIN_SR04_ECHO, HIGH, 30000);
  if (d == 0) return -999;
  board.lastDistance = d * 0.0343f / 2.0f; return board.lastDistance;
}
int read_light() { board.lastLight = analogRead(PIN_LDR); return board.lastLight; }
int read_gas() { board.lastGas = analogRead(PIN_MQ2); return board.lastGas; }
bool read_motion() { board.lastMotion = digitalRead(PIN_PIR) == HIGH; return board.lastMotion; }

void play_wave(float f1, float f2, int dur) {
  f1 = constrain(f1, 20, 5000); f2 = constrain(f2, 20, 5000); dur = constrain(dur, 20, 5000);
  int steps = 20, sd = max(dur / steps, 20);
  for (int i = 0; i < steps; i++) { tone(PIN_BUZZER, (int)(f1 + (f2 - f1) * i / steps), sd); vTaskDelay(pdMS_TO_TICKS(sd)); }
  noTone(PIN_BUZZER);
}

// ===== FACE ANIMATION =====
void drawAnimatedMouth(int f) {
  int x = 64;
  int y = 52;
  int m = ((f % 8) + 8) % 8;
  switch (m) {
    case 0: oled.drawLine(55, y, 73, y); break;
    case 1: oled.drawLine(55, y, 60, y + 2); oled.drawLine(60, y + 2, 68, y + 2); oled.drawLine(68, y + 2, 73, y); break;
    case 2: oled.drawEllipse(x, y, 5, 3); break;
    case 3: oled.drawEllipse(x, y, 8, 5); oled.drawLine(58, y - 1, 70, y - 1); break;
    case 4: oled.drawEllipse(x, y, 6, 6); oled.drawLine(60, y + 1, 68, y + 1); break;
    case 5: oled.drawLine(54, y - 1, 60, y + 3); oled.drawLine(60, y + 3, 68, y + 3); oled.drawLine(68, y + 3, 74, y - 1); break;
    case 6: oled.drawEllipse(x, y, 9, 4); oled.drawLine(57, y - 1, 71, y - 1); break;
    case 7: oled.drawLine(56, y, 62, y + 2); oled.drawLine(62, y + 2, 67, y + 2); oled.drawLine(67, y + 2, 72, y); break;
  }
}

void drawFace() {
  if (oledMux == NULL) return;
  if (xSemaphoreTake(oledMux, pdMS_TO_TICKS(100)) != pdTRUE) return;
  if (oledManualMode) { xSemaphoreGive(oledMux); return; }
  oled.clearBuffer(); oled.setDrawColor(1);
  if (showTextOnOLED) { oled.setFont(u8g2_font_6x12_tf); oled.drawUTF8(5, 25, oledTextToShow.c_str()); }
  else {
    for (int side = 0; side < 2; side++) {
      int x = eyeX + (side == 0 ? -20 : 20);
      bool closed = isBlinking || currentFaceMood == 5 || (currentFaceMood == 4 && side == 0);
      if (closed) { oled.drawLine(x-10, eyeY, x, eyeY+2); oled.drawLine(x, eyeY+2, x+10, eyeY); oled.drawLine(x-10, eyeY+1, x+10, eyeY+1); }
      else {
        oled.drawRBox(x-12, eyeY-13, 25, 27, 9);
        oled.setDrawColor(0); oled.drawDisc(x+pupilX, eyeY+pupilY, 6);
        oled.setDrawColor(1); oled.drawDisc(x+pupilX-2, eyeY+pupilY-2, 2);
        if (currentFaceMood == 2 || currentFaceMood == 3) {
          int slope = currentFaceMood == 2 ? -1 : 1;
          int y1 = eyeY-16+(side==0?slope*4:-slope*4), y2 = eyeY-16+(side==0?-slope*4:slope*4);
          oled.drawLine(x-11, y1, x+11, y2); oled.drawLine(x-11, y1+1, x+11, y2+1);
        }
      }
    }
    if (isSpeaking) drawAnimatedMouth(mouthFrame);
    else {
      int x = eyeX;
      if (currentFaceMood == 1 || currentFaceMood == 4) {
        oled.drawLine(x-12, 45, x-7, 50); oled.drawLine(x-7, 50, x+7, 50);
        oled.drawLine(x+7, 50, x+12, 45); oled.drawLine(x-7, 51, x+7, 51);
      } else if (currentFaceMood == 2) {
        oled.drawLine(x-10, 53, x-5, 48); oled.drawLine(x-5, 48, x+5, 48); oled.drawLine(x+5, 48, x+10, 53);
      } else if (currentFaceMood == 3) {
        oled.drawLine(x-9, 49, x+9, 49); oled.drawLine(x-9, 50, x+9, 50);
      } else if (currentFaceMood == 5) {
        oled.drawCircle(x, 48, 4);
      } else {
        oled.drawLine(x-6, 49, x+6, 49); oled.drawLine(x-6, 50, x+6, 50);
      }
    }
  }
  oled.sendBuffer(); xSemaphoreGive(oledMux);
}

void updateFace() {
  unsigned long now = millis();
  static unsigned long nextBlink = 0, lastFrame = 0;
  static int targetX = 0, targetY = 0;
  if (!nextBlink) nextBlink = now + 3500;
  if (!isBlinking && (long)(now - nextBlink) >= 0) { isBlinking = true; lastBlink = now; }
  else if (isBlinking && now - lastBlink >= 120) { isBlinking = false; nextBlink = now + random(3000, 5000); }
  if (now - lastEyeMove >= 2000) { lastEyeMove = now; targetX = random(-5, 6); targetY = random(-3, 4); }
  if (now - lastFrame < 40) return;
  lastFrame = now;
  if (pupilX < targetX) pupilX++; else if (pupilX > targetX) pupilX--;
  if (pupilY < targetY) pupilY++; else if (pupilY > targetY) pupilY--;
  if (isSpeaking && now - lastMouthFrame >= 120) { lastMouthFrame = now; mouthFrame++; }
  drawFace();
}

// ===== TTS =====
bool ensureAudioReady() { return WiFi.status() == WL_CONNECTED && audioMux != NULL; }
void testAudioOutput() { tone(PIN_BUZZER, 1000, 300); delay(400); noTone(PIN_BUZZER); }

bool downloadTTSChunk(String chunk, String path) {
  if (chunk.length() == 0) return false;
  for (int attempt = 0; attempt < 3; attempt++) {
    WiFiClientSecure client; client.setInsecure(); client.setHandshakeTimeout(30);
    HTTPClient http; http.setConnectTimeout(25000); http.setTimeout(45000); http.setReuse(false);
    String url = String("https://") + AVALAI_HOST + TTS_PATH;
    if (!http.begin(client, url)) { vTaskDelay(pdMS_TO_TICKS(800)); continue; }
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", String("Bearer ") + String(SECRET_AVALAI_KEY));
    JsonDocument req;
    req["model"] = TTS_MODEL; req["input"] = chunk; req["response_format"] = "mp3";
    JsonObject voice = req["voice"].to<JsonObject>();
    voice["name"] = TTS_VOICE; voice["languageCode"] = TTS_LANGUAGE;
    String body; serializeJson(req, body);
    int code = http.POST(body);
    if (code != HTTP_CODE_OK) { http.end(); vTaskDelay(pdMS_TO_TICKS(1500)); continue; }
    LittleFS.remove(path.c_str());
    File file = LittleFS.open(path.c_str(), FILE_WRITE);
    if (!file) { http.end(); vTaskDelay(pdMS_TO_TICKS(500)); continue; }
    WiFiClient* stream = http.getStreamPtr(); int remaining = http.getSize();
    uint8_t buffer[1024]; unsigned long lastData = millis(); bool writeError = false;
    while (http.connected() && (remaining > 0 || remaining == -1)) {
      size_t available = stream->available();
      if (available > 0) {
        size_t amount = min(available, sizeof(buffer));
        int received = stream->readBytes(buffer, amount);
        if (received > 0) {
          size_t written = file.write(buffer, received);
          if (written != (size_t)received) { writeError = true; break; }
          if (remaining > 0) remaining -= received;
          lastData = millis();
        }
      } else {
        if (millis() - lastData > 20000) { writeError = true; break; }
        vTaskDelay(pdMS_TO_TICKS(5));
      }
    }
    file.flush(); size_t fileSize = file.size(); file.close(); http.end();
    if (!writeError && fileSize >= 512) return true;
    LittleFS.remove(path.c_str());
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
  return false;
}

bool playMp3File(String path, unsigned long maxDurationMs) {
  if (!audioMux || xSemaphoreTake(audioMux, pdMS_TO_TICKS(2000)) != pdTRUE) return false;
  audio.stopSong(); audio.setVolume(21); isSpeaking = true;
  if (!audio.connecttoFS(LittleFS, path.c_str())) { isSpeaking = false; xSemaphoreGive(audioMux); return false; }
  unsigned long started = millis(); bool played = false;
  while (audio.isRunning() && millis() - started < maxDurationMs) {
    audio.loop();
    played = true;
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  audio.stopSong(); isSpeaking = false; xSemaphoreGive(audioMux);
  return played;
}

#define TTS_CHUNK_SIZE 200
String getTTSChunk(String text, int& pos) {
  int len = text.length();
  if (pos >= len) return "";
  int end = min(pos + TTS_CHUNK_SIZE, len);
  if (end < len) {
    while (end > pos && (text[end] & 0xC0) == 0x80) end--;
    int b = -1;
    for (int i = end - 1; i > pos + 50; i--) {
      char c = text[i];
      if (c == ' ' || c == '\n' || c == '.' || c == '!' || c == '?' ||
          (uint8_t)c == 0xD8 || c == 0x0C || c == 0x1B || c == 0x1F || c == 0x14) { b = i + 1; break; }
    }
    if (b > pos) end = b;
    else { for (int i = end - 1; i > pos; i--) { if (text[i] == ' ' || text[i] == '\n') { end = i + 1; break; } } }
  }
  if (end <= pos) return "";
  String c = text.substring(pos, end); pos = end; c.trim(); return c;
}

bool playVoice(String text) {
  if (text.length() == 0 || isSilentMode) return false;
  if (!ensureAudioReady()) return false;
  int position = 0, failedChunks = 0;
  bool anySuccess = false;
  while (position < (int)text.length()) {
    if (isSilentMode) break;
    String chunk = getTTSChunk(text, position);
    if (chunk.length() == 0) break;
    bool downloaded = false;
    for (int retry = 0; retry < 3 && !downloaded; retry++) {
      if (isSilentMode) break;
      downloaded = downloadTTSChunk(chunk, "/tts_temp.mp3");
      if (!downloaded) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (!downloaded) { failedChunks++; continue; }
    if (playMp3File("/tts_temp.mp3", 120000)) anySuccess = true;
    LittleFS.remove("/tts_temp.mp3");
    vTaskDelay(pdMS_TO_TICKS(150));
    if (ESP.getFreeHeap() < 40000) { vTaskDelay(pdMS_TO_TICKS(500)); yield(); }
  }
  return anySuccess;
}

void ttsTask(void* p) {
  String* t = (String*)p; if (t) { playVoice(*t); delete t; }
  portENTER_CRITICAL(&ttsMux); ttsBusy = false; ttsTaskHandle = NULL; portEXIT_CRITICAL(&ttsMux);
  vTaskDelete(NULL);
}

bool startTTSTask(String text) {
  if (text.length() == 0 || isSilentMode) return false;
  portENTER_CRITICAL(&ttsMux);
  if (ttsBusy) { portEXIT_CRITICAL(&ttsMux); return false; }
  ttsBusy = true; portEXIT_CRITICAL(&ttsMux);
  String* c = new String(text);
  if (!c) { portENTER_CRITICAL(&ttsMux); ttsBusy = false; portEXIT_CRITICAL(&ttsMux); return false; }
  // ★★★ FIX: 7 arguments for xTaskCreatePinnedToCore ★★★
  if (xTaskCreatePinnedToCore(ttsTask, "ROBI_TTS", 16384, c, 1, &ttsTaskHandle, 0) != pdPASS) {
    delete c; portENTER_CRITICAL(&ttsMux); ttsBusy = false; portEXIT_CRITICAL(&ttsMux); return false;
  }
  return true;
}

// ===== BASE64 =====
static const char B64_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

String base64Encode(const uint8_t* data, size_t len) {
  size_t outLen = ((len + 2) / 3) * 4;
  char* p = (char*)malloc(outLen + 1);
  if (!p) return "";
  char* dst = p;
  for (size_t i = 0; i < len; i += 3) {
    uint32_t n = (data[i] << 16) | (i+1 < len ? data[i+1] << 8 : 0) | (i+2 < len ? data[i+2] : 0);
    *dst++ = B64_CHARS[(n >> 18) & 63];
    *dst++ = B64_CHARS[(n >> 12) & 63];
    *dst++ = (i+1 < len) ? B64_CHARS[(n >> 6) & 63] : '=';
    *dst++ = (i+2 < len) ? B64_CHARS[n & 63] : '=';
  }
  *dst = 0;
  String out = p;
  free(p);
  return out;
}

// ===== OTA =====
bool otaCheckAndUpdate(bool force) {
  if (WiFi.status() != WL_CONNECTED) return false;
  if (otaInProgress) return false;
  otaInProgress = true;

  HTTPClient http;
  WiFiClientSecure client;
  client.setInsecure();
  http.setTimeout(15000);

  String apiUrl = "https://api.github.com/repos/" + String(GITHUB_REPO) + "/releases/latest";
  if (!http.begin(client, apiUrl)) { otaInProgress = false; return false; }
  http.addHeader("Authorization", "token " + String(GITHUB_TOKEN));
  http.addHeader("Accept", "application/vnd.github.v3+json");

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("GitHub API HTTP %d\n", code);
    http.end(); client.stop(); otaInProgress = false; return false;
  }
  String payload = http.getString();
  http.end(); client.stop();

  JsonDocument doc;
  if (deserializeJson(doc, payload)) { otaInProgress = false; return false; }

  String tag = doc["tag_name"] | "";
  String latestVersion = tag;
  if (latestVersion.startsWith("v")) latestVersion.remove(0, 1);

  String binUrl = "";
  JsonArray assets = doc["assets"].as<JsonArray>();
  if (!assets.isNull()) {
    for (JsonVariant a : assets) {
      String name = a["name"] | "";
      if (name.endsWith(".bin")) { binUrl = a["browser_download_url"] | ""; break; }
    }
  }
  if (latestVersion.isEmpty() || binUrl.isEmpty()) {
    Serial.println("OTA: no bin in latest release");
    otaInProgress = false; return false;
  }

  Serial.println("OTA: latest=" + latestVersion + ", current=" + String(ROBI_VERSION));
  if (!force && latestVersion == ROBI_VERSION) { otaInProgress = false; return false; }

  Serial.println("OTA: downloading " + binUrl);
  oledText("OTA: downloading...");

  HTTPClient http2;
  WiFiClientSecure client2;
  client2.setInsecure();
  if (!http2.begin(client2, binUrl)) { otaInProgress = false; return false; }
  http2.setTimeout(60000);
  int code2 = http2.GET();
  if (code2 != HTTP_CODE_OK) {
    Serial.printf("OTA download HTTP %d\n", code2);
    http2.end(); client2.stop(); otaInProgress = false; return false;
  }
  int contentLength = http2.getSize();
  if (contentLength <= 0) {
    Serial.println("OTA: no content length");
    http2.end(); client2.stop(); otaInProgress = false; return false;
  }
  Serial.printf("OTA: size %d bytes\n", contentLength);

  if (!Update.begin(contentLength, U_FLASH)) {
    Update.printError(Serial);
    http2.end(); client2.stop(); otaInProgress = false; return false;
  }
  WiFiClient* streamPtr = http2.getStreamPtr();
  size_t written = Update.writeStream(*streamPtr);
  if (written != (size_t)contentLength) {
    Update.printError(Serial);
    http2.end(); client2.stop(); Update.abort(); otaInProgress = false; return false;
  }
  if (!Update.end() || !Update.isFinished()) {
    Update.printError(Serial);
    http2.end(); client2.stop(); otaInProgress = false; return false;
  }
  http2.end(); client2.stop();
  Serial.println("OTA: SUCCESS. Rebooting...");
  oledText("OTA OK! Rebooting...");
  delay(2000);
  ESP.restart();
  return true;
}

void otaTask(void* p) {
  bool force = (bool)(intptr_t)p;
  otaCheckAndUpdate(force);
  otaTaskRunning = false;
  vTaskDelete(NULL);
}

bool startOtaTask(bool force) {
  if (otaTaskRunning || otaInProgress) return false;
  otaTaskRunning = true;
  // ★★★ FIX: 7 arguments for xTaskCreatePinnedToCore ★★★
  if (xTaskCreatePinnedToCore(otaTask, "OTA_TASK", 12288, (void*)(intptr_t)force, 1, NULL, 0) != pdPASS) {
    otaTaskRunning = false;
    return false;
  }
  return true;
}

bool otaSendSourceAndBuild(const String &sourceCode, const String &version) {
  if (WiFi.status() != WL_CONNECTED) return false;
  HTTPClient http;
  WiFiClientSecure client;
  client.setInsecure();
  http.setTimeout(30000);
  String apiUrl = "https://api.github.com/repos/" + String(GITHUB_REPO) + "/actions/workflows/build.yml/dispatches";
  if (!http.begin(client, apiUrl)) return false;
  http.addHeader("Authorization", "token " + String(GITHUB_TOKEN));
  http.addHeader("Accept", "application/vnd.github.v3+json");
  http.addHeader("Content-Type", "application/json");

  String encoded = base64Encode((const uint8_t*)sourceCode.c_str(), sourceCode.length());
  JsonDocument doc;
  doc["ref"] = GITHUB_BRANCH;
  JsonObject inputs = doc["inputs"].to<JsonObject>();
  inputs["version"] = version;
  inputs["source"] = encoded;
  String body; serializeJson(doc, body);
  int code = http.POST(body);
  http.end(); client.stop();
  Serial.printf("GitHub dispatch HTTP %d\n", code);
  return code == 204 || code == 201 || code == 200;
}

void processOta() {
  if (otaTaskRunning || otaInProgress) return;
  if (millis() - lastOtaCheck < OTA_INTERVAL) return;
  lastOtaCheck = millis();
  startOtaTask(false);
}

// ===== BLOCK INTERPRETER =====
void executeSingleLine(String line) {
  line.trim();
  if (line.length() == 0 || line.startsWith("#") || line.startsWith("import ") || line.startsWith("from ")) return;
  int parenPos = line.indexOf('(');
  if (parenPos > 0) {
    String funcName = line.substring(0, parenPos); funcName.trim();
    if (!isAllowedFunction(funcName)) { Serial.println("BLOCKED: " + funcName); return; }
  }

  if (line.startsWith("silent_mode(")) { isSilentMode = evalExpression(getArgument(line, 0)) == 1; board.silentMode = isSilentMode; return; }
  if (line.startsWith("digital_write(")) digital_write(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)));
  else if (line.startsWith("digital_read(")) setVariable("_last", digital_read(evalExpression(getArgument(line, 0))));
  else if (line.startsWith("analog_write(")) analog_write(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)));
  else if (line.startsWith("analog_read(")) setVariable("_last", analog_read(evalExpression(getArgument(line, 0))));
  else if (line.startsWith("pin_mode(")) pin_mode(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)));
  else if (line.startsWith("set_led(")) {
    board.ledR = constrain((int)evalExpression(getArgument(line, 0)), 0, 255);
    board.ledG = constrain((int)evalExpression(getArgument(line, 1)), 0, 255);
    board.ledB = constrain((int)evalExpression(getArgument(line, 2)), 0, 255);
    rgbLed.setPixelColor(0, rgbLed.Color(board.ledR, board.ledG, board.ledB)); rgbLed.show();
  } else if (line.startsWith("clear_led")) { board.ledR = board.ledG = board.ledB = 0; rgbLed.setPixelColor(0, 0); rgbLed.show(); }
  else if (line.startsWith("write_oled(")) { String v = getArgument(line, 0); v.replace("\"", ""); v.replace("'", ""); oledText(v); }
  else if (line.startsWith("clear_oled")) { oledClear(); }
  else if (line.startsWith("delay(")) delay(constrain((int)evalExpression(getArgument(line, 0)), 0, 10000));
  else if (line.startsWith("read_distance")) setVariable("_last", read_distance());
  else if (line.startsWith("read_light")) setVariable("_last", read_light());
  else if (line.startsWith("read_gas")) setVariable("_last", read_gas());
  else if (line.startsWith("read_motion")) setVariable("_last", read_motion() ? 1 : 0);
  else if (line.startsWith("relay_on")) { digitalWrite(PIN_RELAY, HIGH); board.relayOn = true; }
  else if (line.startsWith("relay_off")) { digitalWrite(PIN_RELAY, LOW); board.relayOn = false; }
  else if (line.startsWith("relay_toggle")) { digitalWrite(PIN_RELAY, !digitalRead(PIN_RELAY)); board.relayOn = digitalRead(PIN_RELAY); }
  else if (line.startsWith("beep(")) tone(PIN_BUZZER, constrain((int)evalExpression(getArgument(line, 0)), 20, 20000), constrain((int)evalExpression(getArgument(line, 1)), 20, 5000));
  else if (line.startsWith("play_wave(")) play_wave(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)), evalExpression(getArgument(line, 2)));
  else if (line.startsWith("print(")) { String v = getArgument(line, 0); v.replace("\"", ""); v.replace("'", ""); Serial.println(v); }
  else if (line.startsWith("set_face(")) { currentFaceMood = constrain((int)evalExpression(getArgument(line, 0)), 0, 5); board.faceMood = currentFaceMood; drawFace(); }
  else if (line.startsWith("test_audio")) { testAudioOutput(); }
  else if (line.startsWith("play_tts(")) { String v = getArgument(line, 0); v.replace("\"", ""); v.replace("'", ""); startTTSTask(v); }
  else if (line.startsWith("play_soroud")) {
    File f = LittleFS.open("/soroud.mp3", "r");
    if (!f) { Serial.println("soroud.mp3 not found!"); tone(PIN_BUZZER, 500, 500); return; }
    f.close(); playMp3File("/soroud.mp3", 300000);
  }
  else if (line.startsWith("i2c_scan")) { board.i2cDevices = i2c_scan(); }
  else if (line.startsWith("i2c_write_byte(")) { setVariable("_last", i2c_write_byte(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)), evalExpression(getArgument(line, 2)))); }
  else if (line.startsWith("i2c_read_byte(")) { setVariable("_last", i2c_read_byte(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)))); }
  else if (line.startsWith("spi_transfer(")) { uint8_t cs = evalExpression(getArgument(line, 0)); pinMode(cs, OUTPUT); digitalWrite(cs, HIGH); setVariable("_last", spi_transfer(cs, evalExpression(getArgument(line, 1)))); }
  else if (line.startsWith("uart_send(")) { String data = getArgument(line, 1); data.replace("\"", ""); data.replace("'", ""); uart_send(evalExpression(getArgument(line, 0)), data); }
  else if (line.startsWith("oled_fill(")) { oledFill(evalExpression(getArgument(line, 0))); }
  else if (line.startsWith("oled_clear")) { oledClear(); }
  else if (line.startsWith("oled_pixel(")) {
    int x = evalExpression(getArgument(line, 0));
    int y = evalExpression(getArgument(line, 1));
    int c = (getArgument(line, 2).length() > 0) ? evalExpression(getArgument(line, 2)) : 1;
    oledPixelFast(x, y, c);
  }
  else if (line.startsWith("oled_line(")) {
    oledLine(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)),
             evalExpression(getArgument(line, 2)), evalExpression(getArgument(line, 3)));
  }
  else if (line.startsWith("oled_rect(")) {
    oledRect(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)),
             evalExpression(getArgument(line, 2)), evalExpression(getArgument(line, 3)),
             evalExpression(getArgument(line, 4)));
  }
  else if (line.startsWith("oled_circle(")) {
    oledCircle(evalExpression(getArgument(line, 0)), evalExpression(getArgument(line, 1)),
               evalExpression(getArgument(line, 2)), evalExpression(getArgument(line, 3)));
  }
  else if (line.startsWith("oled_update")) { oledUpdate(); }
  else if (line.startsWith("oled_invert(")) { oledInvert(evalExpression(getArgument(line, 0))); }
  else if (line.startsWith("oled_text(")) { String v = getArgument(line, 0); v.replace("\"", ""); v.replace("'", ""); oledText(v); }
  else if (line.startsWith("oled_resume")) { oledResumeFace(); }
  else if (line == "break") { pendingFlow.type = 1; }
  else if (line == "continue") { pendingFlow.type = 2; }
}

// ===== CONDITION EVAL =====
String stripOuterParens(String s) {
  s.trim();
  while (s.startsWith("(") && s.endsWith(")")) {
    int depth = 0; bool ok = true;
    for (int i = 0; i < (int)s.length() - 1; i++) {
      if (s[i] == '(') depth++;
      else if (s[i] == ')') { depth--; if (depth == 0) { ok = false; break; } }
    }
    if (ok && depth == 1) { s = s.substring(1, s.length() - 1); s.trim(); }
    else break;
  }
  return s;
}

int findTopLevelOp(String s, const char* op) {
  int len = strlen(op); int depth = 0; bool inQ = false; char qc = 0;
  for (int i = 0; i <= (int)s.length() - len; i++) {
    char c = s[i];
    if ((c == '"' || c == '\'') && (i == 0 || s[i-1] != '\\')) {
      if (!inQ) { inQ = true; qc = c; }
      else if (qc == c) inQ = false;
      continue;
    }
    if (inQ) continue;
    if (c == '(') { depth++; continue; }
    if (c == ')') { depth--; continue; }
    if (depth == 0 && s.substring(i, i + len) == op) return i;
  }
  return -1;
}

bool evalCondition(String cond) {
  cond = stripOuterParens(cond);
  if (cond.length() == 0) return false;

  int orPos = findTopLevelOp(cond, " or ");
  int orLen = 4;
  if (orPos == -1) { orPos = findTopLevelOp(cond, "||"); orLen = 2; }
  if (orPos != -1) {
    return evalCondition(cond.substring(0, orPos)) || evalCondition(cond.substring(orPos + orLen));
  }

  int andPos = findTopLevelOp(cond, " and ");
  int andLen = 5;
  if (andPos == -1) { andPos = findTopLevelOp(cond, "&&"); andLen = 2; }
  if (andPos != -1) {
    return evalCondition(cond.substring(0, andPos)) && evalCondition(cond.substring(andPos + andLen));
  }

  if (cond.startsWith("not ")) return !evalCondition(cond.substring(4));

  const char* ops[] = {"==", "!=", "<=", ">=", "<", ">"};
  for (int k = 0; k < 6; k++) {
    const char* op = ops[k];
    int pos = findTopLevelOp(cond, op);
    if (pos != -1) {
      float lhs = evalExpression(cond.substring(0, pos));
      float rhs = evalExpression(cond.substring(pos + strlen(op)));
      if (strcmp(op, "==") == 0) return lhs == rhs;
      if (strcmp(op, "!=") == 0) return lhs != rhs;
      if (strcmp(op, "<")  == 0) return lhs < rhs;
      if (strcmp(op, ">")  == 0) return lhs > rhs;
      if (strcmp(op, "<=") == 0) return lhs <= rhs;
      if (strcmp(op, ">=") == 0) return lhs >= rhs;
    }
  }
  return evalExpression(cond) != 0;
}

// ===== BLOCK EXECUTOR =====
void executeBlock(LineInfo* lines, int startIdx, int endIdx, int depth) {
  if (depth > 8) return;
  int i = startIdx;
  while (i < endIdx) {
    if (pendingFlow.type != 0) return;

    String line = lines[i].text;
    int myIndent = lines[i].indent;
    if (line.length() == 0 || line.startsWith("#") || line.startsWith("import ") || line.startsWith("from ")) { i++; continue; }

    // ---- FOR ----
    if (line.startsWith("for ")) {
      int colon = line.indexOf(':');
      if (colon == -1) { i++; continue; }
      int spacePos = line.indexOf(' ');
      String varName = line.substring(4, spacePos); varName.trim();
      int rs = line.indexOf("range(");
      float startVal = 0, endVal = 0, stepVal = 1;
      if (rs != -1) {
        int re = line.indexOf(")", rs);
        if (re != -1) {
          String rangeStr = line.substring(rs + 6, re);
          int c1 = -1, c2 = -1, depthP = 0;
          for (int k = 0; k < (int)rangeStr.length(); k++) {
            if (rangeStr[k] == '(') depthP++;
            else if (rangeStr[k] == ')') depthP--;
            else if (rangeStr[k] == ',' && depthP == 0) {
              if (c1 == -1) c1 = k; else if (c2 == -1) c2 = k;
            }
          }
          if (c1 == -1) { startVal = 0; endVal = evalExpression(rangeStr); }
          else if (c2 == -1) { startVal = evalExpression(rangeStr.substring(0, c1)); endVal = evalExpression(rangeStr.substring(c1 + 1)); }
          else { startVal = evalExpression(rangeStr.substring(0, c1)); endVal = evalExpression(rangeStr.substring(c1 + 1, c2)); stepVal = evalExpression(rangeStr.substring(c2 + 1)); }
          if (stepVal == 0) stepVal = 1;
        }
      }
      int blockEnd = i + 1;
      while (blockEnd < endIdx && lines[blockEnd].indent > myIndent) blockEnd++;
      String inlineBody = line.substring(colon + 1); inlineBody.trim();

      float cur = startVal;
      int safety = 0;
      auto condMet = [&]() -> bool {
        if (stepVal > 0) return cur < endVal;
        else return cur > endVal;
      };
      while (condMet() && safety < 500) {
        setVariable(varName, cur);
        if (inlineBody.length() > 0) executeSingleLine(inlineBody);
        else executeBlock(lines, i + 1, blockEnd, depth + 1);
        if (pendingFlow.type == 1) { pendingFlow.type = 0; break; }
        if (pendingFlow.type == 2) { pendingFlow.type = 0; }
        cur += stepVal; safety++;
      }
      pendingFlow.type = 0;
      i = blockEnd; continue;
    }

    // ---- WHILE ----
    if (line.startsWith("while ")) {
      int colon = line.indexOf(':');
      if (colon == -1) { i++; continue; }
      String cond = line.substring(6, colon); cond.trim();
      int blockEnd = i + 1;
      while (blockEnd < endIdx && lines[blockEnd].indent > myIndent) blockEnd++;
      String inlineBody = line.substring(colon + 1); inlineBody.trim();
      int safety = 0;
      while (safety < 500 && evalCondition(cond)) {
        if (inlineBody.length() > 0) executeSingleLine(inlineBody);
        else executeBlock(lines, i + 1, blockEnd, depth + 1);
        if (pendingFlow.type == 1) { pendingFlow.type = 0; break; }
        if (pendingFlow.type == 2) { pendingFlow.type = 0; }
        safety++;
      }
      pendingFlow.type = 0;
      i = blockEnd; continue;
    }

    // ---- IF / ELIF / ELSE ----
    if (line.startsWith("if ")) {
      int colon = line.indexOf(':');
      if (colon == -1) { i++; continue; }
      String cond = line.substring(3, colon); cond.trim();
      String inlineBody = line.substring(colon + 1); inlineBody.trim();

      int blockEnd = i + 1;
      while (blockEnd < endIdx && lines[blockEnd].indent > myIndent) blockEnd++;

      struct Branch { String cond; int start; int end; String inlineBody; bool isElse; };
      Branch branches[16];
      int branchCount = 0;

      branches[branchCount].cond = cond;
      branches[branchCount].start = i + 1;
      branches[branchCount].end = blockEnd;
      branches[branchCount].inlineBody = inlineBody;
      branches[branchCount].isElse = false;
      branchCount++;

      int scan = blockEnd;
      while (scan < endIdx) {
        if (lines[scan].indent != myIndent) break;
        String lt = lines[scan].text;
        if (lt.startsWith("elif ")) {
          int c2 = lt.indexOf(':');
          if (c2 == -1) break;
          String c = lt.substring(5, c2); c.trim();
          String ib = lt.substring(c2 + 1); ib.trim();
          int bEnd = scan + 1;
          while (bEnd < endIdx && lines[bEnd].indent > myIndent) bEnd++;
          branches[branchCount].cond = c;
          branches[branchCount].start = scan + 1;
          branches[branchCount].end = bEnd;
          branches[branchCount].inlineBody = ib;
          branches[branchCount].isElse = false;
          branchCount++;
          scan = bEnd;
        } else if (lt.startsWith("else:")) {
          int bEnd = scan + 1;
          while (bEnd < endIdx && lines[bEnd].indent > myIndent) bEnd++;
          String ib = lt.substring(5); ib.trim();
          branches[branchCount].cond = "";
          branches[branchCount].start = scan + 1;
          branches[branchCount].end = bEnd;
          branches[branchCount].inlineBody = ib;
          branches[branchCount].isElse = true;
          branchCount++;
          scan = bEnd;
          break;
        } else break;
      }

      for (int b = 0; b < branchCount; b++) {
        bool matched = branches[b].isElse ? true : evalCondition(branches[b].cond);
        if (matched) {
          if (branches[b].inlineBody.length() > 0) executeSingleLine(branches[b].inlineBody);
          else executeBlock(lines, branches[b].start, branches[b].end, depth + 1);
          break;
        }
      }

      i = scan; continue;
    }

    if (line.startsWith("else:") || line.startsWith("elif ")) {
      int blockEnd = i + 1;
      while (blockEnd < endIdx && lines[blockEnd].indent > myIndent) blockEnd++;
      i = blockEnd; continue;
    }

    executeSingleLine(line);
    if (pendingFlow.type != 0) return;
    i++;
  }
}

void executePythonCode(String code) {
  Serial.println("=== EXEC CODE START ===");
  Serial.println(code);
  Serial.println("=== EXEC CODE END ===");
  const int MAX_LINES = 100;
  static LineInfo lines[MAX_LINES];
  int lineCount = 0, lineStart = 0;
  while (lineStart < (int)code.length() && lineCount < MAX_LINES) {
    int lineEnd = code.indexOf('\n', lineStart);
    if (lineEnd == -1) lineEnd = code.length();
    String raw = code.substring(lineStart, lineEnd);
    int indent = 0, k = 0;
    while (k < (int)raw.length() && (raw[k] == ' ' || raw[k] == '\t')) { indent++; k++; }
    String trimmed = raw.substring(k); trimmed.trim();
    if (trimmed.length() > 0) { lines[lineCount].text = trimmed; lines[lineCount].indent = indent; lineCount++; }
    lineStart = lineEnd + 1;
  }
  Serial.printf("EXEC: %d lines\n", lineCount);
  pendingFlow.type = 0;
  executeBlock(lines, 0, lineCount, 0);
}

// ===== AI =====
String performWebSearch(String query) {
  if (WiFi.status() != WL_CONNECTED) return "";
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  String url = "https://api.duckduckgo.com/?q=" + query + "&format=json&no_html=1&skip_disambig=1";
  if (!http.begin(client, url)) return "";
  http.setTimeout(10000);
  int code = http.GET();
  if (code != HTTP_CODE_OK) { http.end(); client.stop(); return ""; }
  String payload = http.getString(); http.end(); client.stop();
  JsonDocument doc;
  if (deserializeJson(doc, payload)) return "";
  String result = doc["AbstractText"] | "";
  if (result.length() == 0) result = doc["Answer"] | "";
  if (result.length() == 0) {
    JsonArray topics = doc["RelatedTopics"].as<JsonArray>();
    if (!topics.isNull() && topics.size() > 0) {
      JsonVariant first = topics[0];
      if (first.is<JsonObject>()) result = first["Text"] | "";
    }
  }
  return result;
}

bool downloadImageToBase64(String url, String& base64Out) {
  if (WiFi.status() != WL_CONNECTED) return false;
  Serial.println("downloadImage URL: " + url);
  WiFiClientSecure client; client.setInsecure(); client.setHandshakeTimeout(30);
  HTTPClient http; http.setConnectTimeout(20000); http.setTimeout(60000); http.setReuse(false);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != HTTP_CODE_OK) { http.end(); client.stop(); return false; }
  int contentLen = http.getSize();
  const size_t MAX_IMAGE = 2U * 1024U * 1024U;
  uint8_t* buf = (uint8_t*)ps_malloc(MAX_IMAGE + 1);
  if (!buf) { http.end(); client.stop(); return false; }
  WiFiClient* stream = http.getStreamPtr();
  size_t totalRead = 0; size_t target = (contentLen > 0 && contentLen < MAX_IMAGE) ? contentLen : MAX_IMAGE;
  while (true) {
    int avail = stream->available();
    if (avail > 0) {
      if (totalRead < target) {
        size_t want = min((size_t)avail, target - totalRead);
        int got = stream->readBytes(buf + totalRead, want);
        if (got > 0) totalRead += got;
      } else {
        uint8_t tmp[512]; int r = stream->readBytes(tmp, min(avail, (int)sizeof(tmp)));
        (void)r;
      }
    } else {
      if (!http.connected() && stream->available() == 0) break;
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
  http.end(); client.stop();
  if (totalRead < 256) { free(buf); return false; }
  base64Out = base64Encode(buf, totalRead);
  free(buf);
  return true;
}

String askAI(JsonArray history, String imageBase64 = "") {
  if (WiFi.status() != WL_CONNECTED) return "اینترنت قطع است.";
  String lastUserText = "";
  if (history.size() > 0) {
    JsonObject lastMsg = history[history.size() - 1];
    lastUserText = lastMsg["content"] | "";
  }
  String searchContext = "";
  String t = lastUserText; t.toLowerCase();
  if (t.indexOf("هوا") != -1 || t.indexOf("قیمت") != -1 || t.indexOf("امروز") != -1 ||
      t.indexOf("خبر") != -1 || t.indexOf("نتیجه") != -1 || t.indexOf("دلار") != -1 ||
      t.indexOf("طلا") != -1 || t.indexOf("آخرین") != -1) {
    searchContext = performWebSearch(lastUserText);
  }

  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  String url = String("https://") + AVALAI_HOST + CHAT_PATH;
  if (!http.begin(client, url)) return "خطا در اتصال.";
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + String(SECRET_AVALAI_KEY));
  http.setTimeout(60000);

  JsonDocument req;
  req["model"] = CHAT_MODEL; req["temperature"] = 0.7; req["max_tokens"] = 1500;
  req["tools"][0]["type"] = "web_search";
  JsonArray messages = req["messages"].to<JsonArray>();
  JsonObject sys = messages.add<JsonObject>();
  sys["role"] = "system";
  String sysPrompt =
    "تو ROBI هستی، ربات هوشمند ESP32-S3. فارسی پاسخ بده.\n"
    "نام مالک: ارسلان.\n"
    "تو مستقیماً روی این برد اجرا می‌شوی و کنترل کامل سخت‌افزار را داری.\n"
    "هرگز نگو 'به برد وصل نیستم' یا 'نمی‌توانم'.\n"
    "تو به اینترنت دسترسی داری و می‌توانی جستجو کنی.\n\n"
    "★ تو می‌توانی عکس ببینی.\n"
    "★ توابع OLED:\n"
    "oled_clear() → پاک کردن کل صفحه\n"
    "oled_fill(0/1) → همه سیاه/سفید\n"
    "oled_pixel(x, y, 1/0) → روشن/خاموش کردن یک پیکسل\n"
    "oled_text(\"text\") → نوشتن متن\n"
    "oled_update() → ارسال بافر (بعد از حلقه‌ها صدا بزن)\n"
    "oled_resume() → بازگشت به چهره\n\n"
    "★ حلقه for کار می‌کند (حتی تودرتو، با step مثبت و منفی):\n"
    "for x in range(128):\n"
    "  oled_pixel(x, 0, 1)\n"
    "oled_update()\n"
    "for i in range(10, 0, -1):\n"
    "  print(i)\n\n"
    "★ if / elif / else تک‌خطی و چندخطی کار می‌کند.\n"
    "★ while با break/continue کار می‌کند.\n"
    "★ عملگرها: and, or, not, &&, ||, ==, !=, <, >, <=, >=\n"
    "★ پرانتز در شرط‌ها پشتیبانی می‌شود.\n"
    "★ توابع مثلثاتی: sin(a), cos(a), tan(a), sqrt(a), abs(a), min(a,b), max(a,b)\n"
    "★ برای هر شکلی خودت کد بنویس.\n\n"
    "★ توابع دیگر:\ndigital_write(pin,val)\ndigital_read(pin)\nanalog_write(pin,val)\n"
    "analog_read(pin)\npin_mode(pin,mode)\nset_led(r,g,b)\nclear_led()\n"
    "beep(freq,dur)\nplay_wave(f1,f2,dur)\nrelay_on()\nrelay_off()\nrelay_toggle()\n"
    "read_distance()\nread_light()\nread_gas()\nread_motion()\nsilent_mode(1/0)\n"
    "delay(ms)\nprint(text)\nplay_soroud()\nset_face(mood)\n"
    "i2c_scan()\ni2c_write_byte(a,r,v)\ni2c_read_byte(a,r)\n"
    "spi_transfer(cs,data)\nuart_send(tx,data)\ntest_audio()\nplay_tts(\"text\")\n\n"
    "کد را داخل ```python قرار بده.\n"
    + getBoardStateSummary();
  if (searchContext.length() > 0) sysPrompt += "\nاطلاعات جستجو:\n" + searchContext + "\n";
  sys["content"] = sysPrompt;

  for (JsonVariant item : history) {
    if (!item.is<JsonObject>()) continue;
    const char* role = item["role"] | "";
    const char* content = item["content"] | "";
    if (strcmp(role, "user") != 0 && strcmp(role, "assistant") != 0) continue;
    if (strlen(content) == 0) continue;
    JsonObject m = messages.add<JsonObject>();
    m["role"] = role; m["content"] = content;
  }

  if (imageBase64.length() > 0) {
    JsonObject m = messages.add<JsonObject>();
    m["role"] = "user";
    JsonArray content = m["content"].to<JsonArray>();
    JsonObject textPart = content.add<JsonObject>();
    textPart["type"] = "text";
    textPart["text"] = lastUserText.length() > 0 ? lastUserText : "این عکس را تحلیل کن.";
    JsonObject imgPart = content.add<JsonObject>();
    imgPart["type"] = "image_url";
    JsonObject imgUrl = imgPart["image_url"].to<JsonObject>();
    imgUrl["url"] = "data:image/jpeg;base64," + imageBase64;
  }

  String body; serializeJson(req, body);
  int code = http.POST(body);
  String response = http.getString(); http.end(); client.stop();
  if (code == HTTP_CODE_OK) {
    JsonDocument responseDoc;
    if (!deserializeJson(responseDoc, response)) {
      const char* answer = responseDoc["choices"][0]["message"]["content"] | "";
      if (strlen(answer) > 0) return String(answer);
    }
  }
  Serial.printf("AI HTTP: %d\n", code);
  return "خطا در دریافت پاسخ.";
}

// ===== CODE EXTRACTION =====
String extractCode(String response) {
  String lower = response; lower.toLowerCase();
  int start = -1, hdrLen = 0;
  const char* markers[] = {"```python", "```py", "```cpp", "```c++"};
  for (const char* m : markers) {
    int p = lower.indexOf(m);
    if (p != -1) { start = p; hdrLen = strlen(m); break; }
  }
  if (start == -1) {
    int p = response.indexOf("```");
    if (p == -1) return "";
    int nl = response.indexOf('\n', p);
    if (nl == -1) return "";
    start = nl; hdrLen = 0;
  }
  int begin = start + hdrLen;
  if (hdrLen == 0) begin = start + 1;
  int end = response.indexOf("```", begin);
  if (end == -1) return "";
  String code = response.substring(begin, end);
  code.trim();
  return code;
}

String extractTextReply(String response) {
  String lower = response; lower.toLowerCase();
  int start = -1;
  const char* markers[] = {"```python", "```py", "```cpp", "```c++", "```"};
  for (const char* m : markers) {
    int p = lower.indexOf(m);
    if (p != -1 && (start == -1 || p < start)) { start = p; break; }
  }
  if (start == -1) { response.trim(); return response; }
  String r = response.substring(0, start); r.trim(); return r;
}

// ===== RUBIKA =====
void saveRubikaOffset(String value) {
  if (value.length() == 0) return;
  rubikaOffsetId = value;
  rubikaOffsetDirty = true;
}

void flushRubikaOffset() {
  if (!rubikaOffsetDirty) return;
  if (millis() - lastRubikaOffsetSave < 5000) return;
  if (rubikaOffsetId.length() == 0) return;
  prefs.putString("rubika_offset", rubikaOffsetId);
  rubikaOffsetDirty = false;
  lastRubikaOffsetSave = millis();
  Serial.println("Rubika offset saved: " + rubikaOffsetId);
}

String getRubikaUpdateKey(JsonVariant update) {
  String key = update["update_id"] | "";
  if (key.length() == 0) key = update["new_message"]["message_id"] | "";
  return key;
}
bool isRecentId(String id) {
  if (id.length() == 0) return true;
  for (int i = 0; i < recentCount; i++) if (recentIds[i] == id) return true;
  return false;
}
void addRecentId(String id) {
  if (id.length() == 0) return;
  recentIds[recentIndex] = id; recentIndex = (recentIndex + 1) % 32;
  if (recentCount < 32) recentCount++;
}

void sendRubikaMessage(String message, String chatId) {
  if (WiFi.status() != WL_CONNECTED || message.length() == 0) return;
  for (int attempt = 0; attempt < 3; attempt++) {
    WiFiClientSecure client; client.setInsecure();
    HTTPClient http; http.setTimeout(15000);
    if (!http.begin(client, String("https://botapi.rubika.ir/v3/") + String(SECRET_RUBIKA_TOKEN) + "/sendMessage")) {
      client.stop(); vTaskDelay(pdMS_TO_TICKS(500)); continue;
    }
    http.addHeader("Content-Type", "application/json");
    JsonDocument doc; doc["chat_id"] = chatId; doc["text"] = message;
    String body; serializeJson(doc, body);
    int code = http.POST(body); http.end(); client.stop();
    if (code == HTTP_CODE_OK) return;
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

String getRubikaFileUrl(String fileId) {
  if (WiFi.status() != WL_CONNECTED) return "";
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http; http.setTimeout(15000);
  String url = String("https://botapi.rubika.ir/v3/") + String(SECRET_RUBIKA_TOKEN) + "/getFile";
  if (!http.begin(client, url)) return "";
  http.addHeader("Content-Type", "application/json");
  JsonDocument req; req["file_id"] = fileId;
  String body; serializeJson(req, body);
  int code = http.POST(body);
  String response = http.getString(); http.end(); client.stop();
  if (code != HTTP_CODE_OK) return "";
  JsonDocument doc;
  if (deserializeJson(doc, response)) return "";
  String url1 = doc["data"]["download_url"] | ""; if (url1.length() > 0) return url1;
  String url2 = doc["data"]["file"]["download_url"] | ""; if (url2.length() > 0) return url2;
  String url3 = doc["download_url"] | ""; if (url3.length() > 0) return url3;
  String url4 = doc["data"]["file_url"] | ""; if (url4.length() > 0) return url4;
  String url5 = doc["data"]["url"] | ""; if (url5.length() > 0) return url5;
  return "";
}

bool getRubikaPage(JsonDocument& responseDoc, String& nextOffset) {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClientSecure client; client.setInsecure(); client.setHandshakeTimeout(20);
  HTTPClient http;
  String url = String("https://botapi.rubika.ir/v3/") + String(SECRET_RUBIKA_TOKEN) + "/getUpdates";
  http.setConnectTimeout(15000); http.setTimeout(20000); http.setReuse(false);
  if (!http.begin(client, url)) return false;
  http.addHeader("Content-Type", "application/json");
  JsonDocument req;
  if (rubikaOffsetId.length() > 0) req["offset_id"] = rubikaOffsetId;
  req["limit"] = 10;
  String body; serializeJson(req, body);
  int httpCode = http.POST(body);
  if (httpCode != HTTP_CODE_OK) { http.end(); client.stop(); return false; }
  String response = http.getString(); http.end(); client.stop();
  if (deserializeJson(responseDoc, response)) return false;
  String status = responseDoc["status"] | "";
  if (status != "OK" && status != "ok") return false;
  nextOffset = responseDoc["data"]["next_offset_id"] | "";
  return true;
}

void addReminder(String text, String chatId) {
  long totalMs = 60000;
  auto parseNum = [](String s, int endIdx) -> long {
    int start = endIdx; while (start > 0 && isDigit(s[start-1])) start--;
    String num = s.substring(start, endIdx); return num.length() > 0 ? num.toInt() : 0;
  };
  int idx = text.indexOf("ساعت");
  if (idx != -1) { long h = parseNum(text, idx); if (h > 0) totalMs = h * 3600000L; }
  idx = text.indexOf("دقیقه");
  if (idx != -1) { long m = parseNum(text, idx); if (m > 0) totalMs = m * 60000L; }
  idx = text.indexOf("ثانیه");
  if (idx != -1) { long s = parseNum(text, idx); if (s > 0) totalMs = s * 1000L; }
  for (int i = 0; i < MAX_REMINDERS; i++) {
    if (!reminders[i].active) {
      reminders[i].active = true; reminders[i].triggerTime = millis() + totalMs;
      reminders[i].message = text; reminders[i].chatId = chatId; reminders[i].repeatCount = 0;
      sendRubikaMessage("✅ یادآور ثبت شد: " + text, chatId); return;
    }
  }
  sendRubikaMessage("❌ حافظه یادآورها پر است.", chatId);
}

bool checkDirectCommand(String text) {
  String t = text; t.trim(); t.toLowerCase();
  if (t.length() == 0) return false;

  if (t == "سلام" || t == "درود" || t == "خوبی" || t == "چطوری" || t == "ممنون" || t == "مرسی" || t == "خداحافظ") return false;

  if (t.startsWith("یادآور ") || t.startsWith("یادم بنداز ") || t.indexOf("یادآور کن") != -1) {
    addReminder(text, String(SECRET_RUBIKA_CHAT)); return true;
  }
  if (t == "لیست یادآورها" || t == "لیست یادآور") {
    String list = "📋 لیست یادآورها:\n"; int count = 0;
    for (int i = 0; i < MAX_REMINDERS; i++) if (reminders[i].active) { list += "- " + reminders[i].message + "\n"; count++; }
    if (count == 0) list = "هیچ یادآور فعالی ندارید.";
    sendRubikaMessage(list, String(SECRET_RUBIKA_CHAT)); return true;
  }

  if (t == "حالت نگهبانی" || t == "حالت نگهبانی روشن") {
    isSecurityMode = true; sendRubikaMessage("🛡️ حالت نگهبانی فعال شد.", String(SECRET_RUBIKA_CHAT)); return true;
  }
  if (t == "لغو نگهبانی" || t == "حالت نگهبانی خاموش") {
    isSecurityMode = false; sendRubikaMessage("🔓 حالت نگهبانی غیرفعال شد.", String(SECRET_RUBIKA_CHAT)); return true;
  }

  if (t.startsWith("led rgb ")) {
    int r = 0, g = 0, b = 0;
    sscanf(t.c_str(), "led rgb %d %d %d", &r, &g, &b);
    executeSingleLine("set_led(" + String(r) + "," + String(g) + "," + String(b) + ")");
    sendRubikaMessage("💡 LED = (" + String(r) + "," + String(g) + "," + String(b) + ")", String(SECRET_RUBIKA_CHAT));
    return true;
  }
  bool ledCmd = t.startsWith("led ") || t.startsWith("چراغ ") || t.startsWith("لامپ ");
  if (ledCmd) {
    if (t.indexOf("قرمز") != -1)       { executeSingleLine("set_led(255,0,0)");   sendRubikaMessage("💡 LED قرمز شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("سبز") != -1 && t.indexOf("یشمی") == -1) { executeSingleLine("set_led(0,255,0)");   sendRubikaMessage("💡 LED سبز شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("آبی") != -1 || t.indexOf("ابی") != -1)  { executeSingleLine("set_led(0,0,255)");   sendRubikaMessage("💡 LED آبی شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("زرد") != -1)       { executeSingleLine("set_led(255,255,0)"); sendRubikaMessage("💡 LED زرد شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("سفید") != -1)      { executeSingleLine("set_led(255,255,255)"); sendRubikaMessage("💡 LED سفید شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("نارنجی") != -1)    { executeSingleLine("set_led(255,165,0)"); sendRubikaMessage("💡 LED نارنجی شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("بنفش") != -1)      { executeSingleLine("set_led(128,0,128)"); sendRubikaMessage("💡 LED بنفش شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("صورتی") != -1)     { executeSingleLine("set_led(255,192,203)"); sendRubikaMessage("💡 LED صورتی شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("یشمی") != -1)      { executeSingleLine("set_led(0,128,0)");   sendRubikaMessage("💡 LED یشمی شد.", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("خاموش") != -1)     { executeSingleLine("clear_led()");        sendRubikaMessage("💡 LED خاموش شد.", String(SECRET_RUBIKA_CHAT)); return true; }
  }

  String tNorm = t;
  tNorm.replace("اولد", "oled"); tNorm.replace("اولِد", "oled");
  if (tNorm.indexOf("oled") != -1 && tNorm.indexOf("خاموش") != -1) {
    executeSingleLine("oled_fill(0)"); sendRubikaMessage("OLED خاموش شد.", String(SECRET_RUBIKA_CHAT)); return true;
  }
  if (tNorm.indexOf("oled") != -1 && tNorm.indexOf("روشن") != -1) {
    executeSingleLine("oled_fill(1)"); sendRubikaMessage("OLED روشن شد.", String(SECRET_RUBIKA_CHAT)); return true;
  }
  if ((t.indexOf("چهره") != -1 && t.indexOf("برگرد") != -1) || t == "چهره") {
    oledResumeFace(); sendRubikaMessage("چهره برگشت.", String(SECRET_RUBIKA_CHAT)); return true;
  }

  if (t.startsWith("چهره ")) {
    if (t.indexOf("خوشحال") != -1 || t.indexOf("شاد") != -1) { executeSingleLine("set_face(1)"); sendRubikaMessage("😊", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("غمگین") != -1 || t.indexOf("ناراحت") != -1) { executeSingleLine("set_face(2)"); sendRubikaMessage("😢", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("عصبانی") != -1) { executeSingleLine("set_face(3)"); sendRubikaMessage("😠", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("چشمک") != -1)   { executeSingleLine("set_face(4)"); sendRubikaMessage("😉", String(SECRET_RUBIKA_CHAT)); return true; }
    if (t.indexOf("عادی") != -1)   { executeSingleLine("set_face(0)"); sendRubikaMessage("🙂", String(SECRET_RUBIKA_CHAT)); return true; }
  }

  if (t == "رله روشن" || t == "relay on") { executeSingleLine("relay_on()"); sendRubikaMessage("⚡ رله روشن شد.", String(SECRET_RUBIKA_CHAT)); return true; }
  if (t == "رله خاموش" || t == "relay off") { executeSingleLine("relay_off()"); sendRubikaMessage("⚡ رله خاموش شد.", String(SECRET_RUBIKA_CHAT)); return true; }

  if (t == "فاصله" || t == "read distance") {
    float d = read_distance();
    if (d < 0) sendRubikaMessage("سنسور فاصله پاسخی دریافت نکرد.", String(SECRET_RUBIKA_CHAT));
    else sendRubikaMessage("فاصله: " + String(d, 1) + " سانتی‌متر", String(SECRET_RUBIKA_CHAT));
    return true;
  }
  if (t == "نور" || t == "read light") { sendRubikaMessage("نور: " + String(read_light()), String(SECRET_RUBIKA_CHAT)); return true; }
  if (t == "گاز" || t == "read gas") { sendRubikaMessage("گاز: " + String(read_gas()), String(SECRET_RUBIKA_CHAT)); return true; }
  if (t == "حرکت" || t == "read motion") { sendRubikaMessage(String("حرکت: ") + (read_motion() ? "بله" : "خیر"), String(SECRET_RUBIKA_CHAT)); return true; }

  if (t == "سرود ملی" || t == "play soroud") { executeSingleLine("play_soroud()"); return true; }
  if (t == "اسکن i2c" || t == "i2c scan") {
    String r = i2c_scan(); sendRubikaMessage("دستگاه‌های I2C: " + r, String(SECRET_RUBIKA_CHAT)); return true;
  }
  if (t == "تست صدا" || t == "test audio") {
    testAudioOutput(); sendRubikaMessage("تست صدا انجام شد.", String(SECRET_RUBIKA_CHAT)); return true;
  }
  if (t == "فراموش کن" || t == "پاک کن" || t == "clear") {
    clearChatHistory(); sendRubikaMessage("حافظه گفتگو پاک شد.", String(SECRET_RUBIKA_CHAT)); return true;
  }

  if (t == "آپدیت" || t == "بروزرسانی" || t == "/ota") {
    sendRubikaMessage("🔄 بررسی OTA از GitHub...", String(SECRET_RUBIKA_CHAT));
    if (startOtaTask(true)) {
      sendRubikaMessage("⏳ در حال بررسی و آپدیت...", String(SECRET_RUBIKA_CHAT));
    } else {
      sendRubikaMessage("⏳ OTA در حال اجرا است یا خطایی رخ داد.", String(SECRET_RUBIKA_CHAT));
    }
    return true;
  }

  if (t == "کد جدید بساز" || t == "تولید و آپلود" || t.startsWith("کد جدید بساز ")) {
    sendRubikaMessage("🤖 در حال تولید کد توسط AI...", String(SECRET_RUBIKA_CHAT));
    String prompt = "یک کد کامل Arduino ESP32-S3 برای این درخواست بنویس، بدون کتابخانه غیرضروری و با setup()/loop() کامل. فقط کد را بده (بدون توضیح): " + text;
    JsonDocument aiDoc; JsonArray history = aiDoc["history"].to<JsonArray>();
    JsonObject user = history.add<JsonObject>();
    user["role"] = "user"; user["content"] = prompt;
    String sourceCode = askAI(history);
    sourceCode.replace("```cpp", ""); sourceCode.replace("```python", ""); sourceCode.replace("```", ""); sourceCode.trim();
    if (sourceCode.length() < 50) {
      sendRubikaMessage("❌ کد تولید نشد.", String(SECRET_RUBIKA_CHAT)); return true;
    }
    sendRubikaMessage("📤 ارسال به GitHub Actions برای کامپایل...", String(SECRET_RUBIKA_CHAT));
    String newVersion = String("7.0.") + String(random(10, 999));
    if (otaSendSourceAndBuild(sourceCode, newVersion)) {
      sendRubikaMessage("✅ در حال کامپایل در GitHub. لطفاً ۲ دقیقه صبر کنید سپس /ota بفرستید.", String(SECRET_RUBIKA_CHAT));
    } else {
      sendRubikaMessage("❌ خطا در ارسال. توکن یا نام مخزن را بررسی کنید.", String(SECRET_RUBIKA_CHAT));
    }
    return true;
  }

  if (t == "/version") {
    sendRubikaMessage("نسخه: " + String(ROBI_VERSION), String(SECRET_RUBIKA_CHAT)); return true;
  }
  return false;
}

void processReminders() {
  unsigned long now = millis();
  for (int i = 0; i < MAX_REMINDERS; i++) {
    if (reminders[i].active && now >= reminders[i].triggerTime) {
      sendRubikaMessage("⏰ یادآوری: " + reminders[i].message, reminders[i].chatId);
      startTTSTask("یادآوری: " + reminders[i].message);
      reminders[i].repeatCount++;
      if (reminders[i].repeatCount < 3) reminders[i].triggerTime = now + 60000UL;
      else reminders[i].active = false;
    }
  }
}

void processSecurity() {
  if (!isSecurityMode) return;
  if (millis() - lastSecurityCheck < SECURITY_INTERVAL) return;
  lastSecurityCheck = millis();
  if (read_motion() && millis() - lastSecurityAlert > SECURITY_COOLDOWN) {
    lastSecurityAlert = millis();
    sendRubikaMessage("🚨 هشدار! حرکت مشکوک تشخیص داده شد.", String(SECRET_RUBIKA_CHAT));
  }
}

void checkRubikaMessages() {
  if (millis() - lastRubikaCheck < RUBIKA_INTERVAL) return;
  if (WiFi.status() != WL_CONNECTED) return;
  lastRubikaCheck = millis();

  if (!rubikaInitialized) {
    Serial.println("RUBIKA STARTUP: clearing old messages...");
    for (int page = 0; page < 20; page++) {
      if (WiFi.status() != WL_CONNECTED) return;
      JsonDocument responseDoc; String nextOffset = "";
      if (!getRubikaPage(responseDoc, nextOffset)) return;
      JsonArray updates = responseDoc["data"]["updates"].as<JsonArray>();
      if (updates.isNull() || updates.size() == 0) {
        rubikaInitialized = true; Serial.println("RUBIKA READY"); return;
      }
      if (nextOffset.length() == 0 || nextOffset == rubikaOffsetId) return;
      saveRubikaOffset(nextOffset);
      vTaskDelay(pdMS_TO_TICKS(100));
    }
    return;
  }

  JsonDocument responseDoc; String nextOffset = "";
  if (!getRubikaPage(responseDoc, nextOffset)) return;
  JsonArray updates = responseDoc["data"]["updates"].as<JsonArray>();
  if (updates.isNull() || updates.size() == 0) return;
  if (nextOffset.length() > 0 && nextOffset != rubikaOffsetId) saveRubikaOffset(nextOffset);

  for (JsonVariant update : updates) {
    String updateType = update["type"] | "";
    if (updateType != "NewMessage") continue;
    if (!update["new_message"].is<JsonObject>()) continue;
    String chatId = update["chat_id"] | "";
    String updateKey = getRubikaUpdateKey(update);
    if (updateKey.length() == 0) continue;
    if (isRecentId(updateKey)) continue;
    addRecentId(updateKey);

    String text = update["new_message"]["text"] | "";
    String fileId = "";
    if (update["new_message"]["file"].is<JsonObject>()) {
      fileId = update["new_message"]["file"]["id"] | "";
      if (fileId.length() == 0) fileId = update["new_message"]["file"]["file_id"] | "";
    }
    if (fileId.length() == 0 && update["new_message"]["photo"].is<JsonObject>()) {
      fileId = update["new_message"]["photo"]["id"] | "";
      if (fileId.length() == 0) fileId = update["new_message"]["photo"]["file_id"] | "";
    }
    if (fileId.length() == 0 && update["new_message"]["image"].is<JsonObject>()) {
      fileId = update["new_message"]["image"]["id"] | "";
      if (fileId.length() == 0) fileId = update["new_message"]["image"]["file_id"] | "";
    }

    if (text.length() == 0 && fileId.length() == 0) continue;
    Serial.println("Rubika: " + (text.length() > 0 ? text : "[IMAGE]"));

    if (fileId.length() > 0) {
      if (!aiMux || xSemaphoreTake(aiMux, pdMS_TO_TICKS(100)) != pdTRUE) {
        sendRubikaMessage("در حال پردازش...", chatId); continue;
      }
      sendRubikaMessage("📷 عکس دریافت شد...", chatId);
      String fileUrl = getRubikaFileUrl(fileId);
      if (fileUrl.length() == 0) { sendRubikaMessage("خطا: لینک دریافت نشد.", chatId); xSemaphoreGive(aiMux); continue; }
      String imgBase64;
      if (!downloadImageToBase64(fileUrl, imgBase64)) { sendRubikaMessage("خطا: دانلود ناموفق.", chatId); xSemaphoreGive(aiMux); continue; }
      JsonDocument aiDoc; JsonArray history = aiDoc["history"].to<JsonArray>();
      for (int h = 0; h < chatHistoryCount; h++) { JsonObject m = history.add<JsonObject>(); m["role"] = chatHistoryRole[h]; m["content"] = chatHistoryContent[h]; }
      String userMsg = text.length() > 0 ? text : "این عکس را تحلیل کن.";
      JsonObject user = history.add<JsonObject>(); user["role"] = "user"; user["content"] = userMsg;
      addChatHistory("user", userMsg);
      String aiResponse = askAI(history, imgBase64);
      String code = extractCode(aiResponse);
      String answer = extractTextReply(aiResponse);
      if (code.length() > 0) executePythonCode(code);
      if (answer.length() > 0) { sendRubikaMessage(answer, chatId); startTTSTask(answer); addChatHistory("assistant", answer); }
      xSemaphoreGive(aiMux); continue;
    }

    if (text == "/start") continue;
    if (checkDirectCommand(text)) continue;
    if (!aiMux || xSemaphoreTake(aiMux, pdMS_TO_TICKS(100)) != pdTRUE) {
      sendRubikaMessage("در حال پردازش...", chatId); continue;
    }
    JsonDocument aiDoc; JsonArray history = aiDoc["history"].to<JsonArray>();
    for (int h = 0; h < chatHistoryCount; h++) { JsonObject m = history.add<JsonObject>(); m["role"] = chatHistoryRole[h]; m["content"] = chatHistoryContent[h]; }
    JsonObject user = history.add<JsonObject>(); user["role"] = "user"; user["content"] = text;
    addChatHistory("user", text);
    String aiResponse = askAI(history);
    String code = extractCode(aiResponse);
    String answer = extractTextReply(aiResponse);
    if (code.length() > 0) executePythonCode(code);
    if (answer.length() > 0) { sendRubikaMessage(answer, chatId); startTTSTask(answer); addChatHistory("assistant", answer); }
    xSemaphoreGive(aiMux);
  }
}

// ===== WEB SERVER =====
bool checkApiToken() {
  if (!server.hasHeader("X-API-Token")) return false;
  return server.header("X-API-Token") == String(SECRET_API_TOKEN);
}

void handleRoot() {
  if (!server.authenticate(SECRET_WEB_USER, SECRET_WEB_PASS)) return;
  String html =
    "<!DOCTYPE html><html dir='rtl'><head><meta charset='UTF-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>IRON ROBI v" ROBI_VERSION "</title>"
    "<style>body{background:#050505;color:#0fc;font-family:Tahoma;padding:15px}"
    "input,button{padding:10px;margin:5px;border-radius:8px;border:1px solid #0fc;"
    "background:#000;color:#0fc;font-family:Tahoma}button{background:#0fc;color:#000;"
    "font-weight:bold;cursor:pointer}</style></head><body>"
    "<h2>IRON ROBI v" ROBI_VERSION "</h2>"
    "<p>وضعیت: <span id='s'>...</span></p>"
    "<input id='m' placeholder='پیام...' style='width:70%'>"
    "<button onclick='send()'>ارسال</button>"
    "<button onclick='ota()'>OTA آپدیت</button>"
    "<button onclick='cmd(\"oled_fill(0)\")'>خاموش OLED</button>"
    "<button onclick='cmd(\"oled_fill(1)\")'>روشن OLED</button>"
    "<button onclick='cmd(\"oled_resume()\")'>چهره</button>"
    "<script>"
    "async function send(){let m=document.getElementById('m').value;"
    "if(!m)return;document.getElementById('s').textContent='...';"
    "let r=await fetch('/api/chat',{method:'POST',headers:{'Content-Type':'application/json',"
    "'X-API-Token':'" + String(SECRET_API_TOKEN) + "'},body:JSON.stringify({history:[{role:'user',content:m}]})});"
    "let d=await r.json();document.getElementById('s').textContent=d.answer||'خطا';}"
    "async function ota(){document.getElementById('s').textContent='OTA...';"
    "let r=await fetch('/api/ota',{method:'POST',headers:{'X-API-Token':'" + String(SECRET_API_TOKEN) + "'}});"
    "let d=await r.json();document.getElementById('s').textContent=JSON.stringify(d);}"
    "async function cmd(c){"
    "await fetch('/api/exec',{method:'POST',headers:{'Content-Type':'application/json',"
    "'X-API-Token':'" + String(SECRET_API_TOKEN) + "'},body:JSON.stringify({code:c})});"
    "document.getElementById('s').textContent='اجرا شد: '+c;}"
    "</script></body></html>";
  server.send(200, "text/html; charset=utf-8", html);
}

void handleChat() {
  if (!checkApiToken()) { server.send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
  if (!server.hasArg("plain")) { server.send(400, "application/json", "{\"error\":\"No Data\"}"); return; }
  JsonDocument req;
  if (deserializeJson(req, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"JSON Invalid\"}"); return; }
  JsonArray history = req["history"].as<JsonArray>();
  if (history.isNull() || history.size() == 0) { server.send(400, "application/json", "{\"error\":\"No History\"}"); return; }
  if (!aiMux || xSemaphoreTake(aiMux, pdMS_TO_TICKS(100)) != pdTRUE) { server.send(503, "application/json", "{\"error\":\"AI Busy\"}"); return; }
  String response = askAI(history);
  String textReply = extractTextReply(response);
  String code = extractCode(response);
  JsonDocument out; out["answer"] = textReply; out["code"] = code;
  String outStr; serializeJson(out, outStr);
  server.send(200, "application/json; charset=utf-8", outStr);
  xSemaphoreGive(aiMux);
  if (code.length() == 0 && textReply.length() > 0) startTTSTask(textReply);
}

void handleExec() {
  if (!checkApiToken()) { server.send(401, "text/plain", "unauthorized"); return; }
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "no body"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "invalid json"); return; }
  String code = doc["code"] | "";
  if (code.length() == 0) { server.send(400, "text/plain", "no code"); return; }
  executePythonCode(code);
  server.send(200, "text/plain", "executed");
}

void handleState() {
  if (!checkApiToken()) { server.send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
  JsonDocument doc;
  doc["led_r"] = board.ledR; doc["led_g"] = board.ledG; doc["led_b"] = board.ledB;
  doc["relay"] = board.relayOn; doc["face"] = board.faceMood;
  doc["silent"] = board.silentMode;
  doc["distance"] = board.lastDistance; doc["light"] = board.lastLight;
  doc["gas"] = board.lastGas; doc["motion"] = board.lastMotion;
  doc["i2c"] = board.i2cDevices;
  doc["oled_mode"] = oledManualMode ? "manual" : "face";
  doc["uptime"] = millis() / 1000;
  doc["free_heap"] = ESP.getFreeHeap();
  doc["psram"] = ESP.getPsramSize();
  doc["psram_free"] = ESP.getFreePsram();
  doc["version"] = ROBI_VERSION;
  doc["ota_running"] = otaTaskRunning;
  String out; serializeJson(doc, out);
  server.send(200, "application/json; charset=utf-8", out);
}

void handleOta() {
  if (!checkApiToken()) { server.send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
  if (otaTaskRunning || otaInProgress) {
    server.send(409, "application/json", "{\"error\":\"OTA already running\"}");
    return;
  }
  if (startOtaTask(true)) {
    server.send(200, "application/json", "{\"ok\":true,\"triggered\":true}");
  } else {
    server.send(500, "application/json", "{\"error\":\"failed to start OTA\"}");
  }
}

// ===== SETUP =====
void setup() {
  Serial.begin(115200); delay(500);
  randomSeed(esp_random());
  Serial.println("\n=== IRON ROBI v" ROBI_VERSION " STARTING ===");
  Serial.println("PSRAM: " + String(ESP.getPsramSize()) + ", free: " + String(ESP.getFreePsram()));

  clearChatHistory();
  oledMux = xSemaphoreCreateMutex();
  audioMux = xSemaphoreCreateMutex();
  aiMux = xSemaphoreCreateMutex();
  i2cMux = xSemaphoreCreateMutex();

  pinMode(PIN_SR04_TRIG, OUTPUT); pinMode(PIN_SR04_ECHO, INPUT);
  pinMode(PIN_LDR, INPUT); pinMode(PIN_MQ2, INPUT); pinMode(PIN_PIR, INPUT);
  pinMode(PIN_RELAY, OUTPUT); pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_RELAY, LOW); digitalWrite(PIN_BUZZER, LOW);

  Wire.begin(I2C_SDA, I2C_SCL); Wire.setClock(100000);
  SPI.begin(SPI_CLK, SPI_MISO, SPI_MOSI, SPI_CS);

  if (!LittleFS.begin(true)) Serial.println("LittleFS Failed");
  else { Serial.println("LittleFS Ready"); LittleFS.remove("/tts_temp.mp3"); LittleFS.remove("/audio.webm"); }

  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolume(21);

  rgbLed.begin(); rgbLed.setBrightness(100); rgbLed.setPixelColor(0, 0); rgbLed.show();
  prefs.begin("robi_mem", false);
  rubikaOffsetId = prefs.getString("rubika_offset", "");

  WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true); WiFi.persistent(false);
  WiFi.begin(SECRET_WIFI_SSID, SECRET_WIFI_PASS);
  Serial.print("Connecting WiFi");
  unsigned long st = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - st < 25000) { delay(500); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED) Serial.println("\nWiFi: " + WiFi.localIP().toString());
  else Serial.println("\nWiFi Failed");

  oled.begin(); oled.clearBuffer(); oled.setFont(u8g2_font_6x12_tf);
  oled.drawUTF8(5, 25, "IRON ROBI"); oled.drawUTF8(5, 45, ROBI_VERSION); oled.sendBuffer();
  delay(1000);
  oledManualMode = false;

  rubikaInitialized = false;
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/chat", HTTP_POST, handleChat);
  server.on("/api/exec", HTTP_POST, handleExec);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/ota", HTTP_POST, handleOta);
  server.begin();
  Serial.println("READY");
}

// ===== LOOP =====
void loop() {
  server.handleClient();
  updateFace();
  checkRubikaMessages();
  processReminders();
  processSecurity();
  processOta();
  flushRubikaOffset();
  delay(2);
}
// END OF IRON ROBI v7.0.1
