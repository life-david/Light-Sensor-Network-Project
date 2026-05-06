#include <WiFi.h>
#include <esp_now.h>
#include <SPI.h>
#include <WebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define CS_PIN 5
#define NODE_ID 4
#define ALERT_LED 27
#define RELAY_PIN 26
#define THRESHOLD 100

#define RELAY_ON  LOW
#define RELAY_OFF HIGH

LiquidCrystal_I2C lcd(0x27, 16, 2);

const char* ssid = "ESP32_LIGHT";
const char* password = "12345678";

WebServer server(80);

// MAC SLAVE
uint8_t slave1[] = {0xA4, 0xF0, 0x0F, 0x77, 0x0A, 0xE0};
uint8_t slave2[] = {0xD4, 0xE9, 0xF4, 0xF9, 0xAB, 0xE8};
uint8_t slave3[] = {0xD4, 0xE9, 0xF4, 0xFA, 0x0B, 0x18};

uint8_t* peers[5] = {NULL, slave1, slave2, slave3, NULL};

typedef struct {
  int id;
  int ldr;
} SensorData;

typedef struct {
  int id;
  bool relayCmd;
} ControlPacket;

SensorData incoming;
ControlPacket cmd;

int ldr_values[5] = {0};
unsigned long lastUpdate[5] = {0};
unsigned long TIMEOUT = 3000;

// ===== MCP3008 =====
int readMCP3008(int channel) {
  byte command = 0b00000001;
  byte config = (0b1000 | channel) << 4;

  digitalWrite(CS_PIN, LOW);
  SPI.transfer(command);
  byte highByte = SPI.transfer(config);
  byte lowByte = SPI.transfer(0x00);
  digitalWrite(CS_PIN, HIGH);

  return ((highByte & 0x03) << 8) | lowByte;
}

// ===== RECEIVE =====
void onReceive(const uint8_t * mac, const uint8_t *incomingData, int len) {
  memcpy(&incoming, incomingData, sizeof(incoming));
  ldr_values[incoming.id] = incoming.ldr;
  lastUpdate[incoming.id] = millis();
}

// ===== SEND RELAY =====
void sendRelay(int node, bool state) {
  cmd.id = node;
  cmd.relayCmd = state;
  esp_now_send(peers[node], (uint8_t *)&cmd, sizeof(cmd));
}

// ===== WEB DATA =====
void handleData() {
  String json = "{";
  json += "\"n1\":" + String(ldr_values[1]) + ",";
  json += "\"n2\":" + String(ldr_values[2]) + ",";
  json += "\"n3\":" + String(ldr_values[3]) + ",";
  json += "\"n4\":" + String(ldr_values[4]);
  json += "}";
  server.send(200, "application/json", json);
}

// ===== WEB UI =====
void handleRoot() {
  String html = "<html><body><h2>LIGHT SYSTEM</h2>";

  for(int i=1;i<=4;i++){
    html += "Node " + String(i) + ": <span id='n"+String(i)+"'>0</span> ";
    html += "<button onclick='on("+String(i)+")'>ON</button>";
    html += "<button onclick='off("+String(i)+")'>OFF</button><br>";
  }

  html += "<script>";
  html += "function on(n){ fetch('/on?node='+n); }";
  html += "function off(n){ fetch('/off?node='+n); }";
  html += "setInterval(()=>{fetch('/data').then(r=>r.json()).then(d=>{";
  html += "n1.innerText=d.n1;";
  html += "n2.innerText=d.n2;";
  html += "n3.innerText=d.n3;";
  html += "n4.innerText=d.n4;";
  html += "});},1000);";
  html += "</script></body></html>";

  server.send(200, "text/html", html);
}

// ===== ON/OFF =====
void handleOn() {
  int node = server.arg("node").toInt();

  if(node == 4){
    digitalWrite(RELAY_PIN, RELAY_ON);
  } else {
    sendRelay(node, true);
  }

  server.send(200, "text/plain", "OK");
}

void handleOff() {
  int node = server.arg("node").toInt();

  if(node == 4){
    digitalWrite(RELAY_PIN, RELAY_OFF);
  } else {
    sendRelay(node, false);
  }

  server.send(200, "text/plain", "OK");
}

// ===== SETUP =====
void setup() {
  Serial.begin(115200);

  SPI.begin(18,19,23,CS_PIN);
  pinMode(CS_PIN, OUTPUT);

  pinMode(ALERT_LED, OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);

  digitalWrite(RELAY_PIN, RELAY_OFF);

  lcd.init();
  lcd.backlight();

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(ssid, password);
  WiFi.disconnect();

  esp_now_init();
  esp_now_register_recv_cb(onReceive);

  esp_now_peer_info_t peerInfo = {};
  for(int i=1;i<=3;i++){
    memcpy(peerInfo.peer_addr, peers[i], 6);
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
  }

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/on", handleOn);
  server.on("/off", handleOff);
  server.begin();
}

// ===== LOOP =====
void loop() {

  ldr_values[4] = readMCP3008(0);

  for(int i=1;i<=3;i++){
    if(millis()-lastUpdate[i] > TIMEOUT){
      ldr_values[i] = 0;
    }
  }

  digitalWrite(ALERT_LED, ldr_values[4] < THRESHOLD);

  lcd.setCursor(0,0);
  lcd.print("1:"); lcd.print(ldr_values[1]); lcd.print("   ");
  lcd.setCursor(8,0);
  lcd.print("2:"); lcd.print(ldr_values[2]); lcd.print("   ");

  lcd.setCursor(0,1);
  lcd.print("3:"); lcd.print(ldr_values[3]); lcd.print("   ");
  lcd.setCursor(8,1);
  lcd.print("4:"); lcd.print(ldr_values[4]); lcd.print("   ");

  server.handleClient();
  delay(200);
}