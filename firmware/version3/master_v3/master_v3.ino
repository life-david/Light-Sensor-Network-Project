// ===== BLYNK =====
#define BLYNK_TEMPLATE_ID "TMPL6xoC5_kN8"
#define BLYNK_TEMPLATE_NAME "Light sensor project"
#define BLYNK_AUTH_TOKEN "5-Q0ncasyyH6c4O3FyM7nEL38xrMHoQy"
#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <esp_now.h>
#include <SPI.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ===== WIFI =====
char ssid[] = "HungDP";
char pass[] = "1vuonchuoigan9";
#define WIFI_TIMEOUT 10000

// ===== PIN =====
#define CS_PIN 5
#define RELAY_PIN 26
#define ALERT_LED 27
#define THRESHOLD 100

#define RELAY_ON  LOW
#define RELAY_OFF HIGH

LiquidCrystal_I2C lcd(0x27, 16, 2);

// ===== MAC SLAVE =====
uint8_t slave1[] = {0xA4,0xF0,0x0F,0x77,0x0A,0xE0};
uint8_t slave2[] = {0xD4,0xE9,0xF4,0xF9,0xAB,0xE8};
uint8_t slave3[] = {0xD4,0xE9,0xF4,0xFA,0x0B,0x18};
uint8_t* peers[5] = {NULL, slave1, slave2, slave3, NULL};

// ===== DATA =====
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

#define TIMEOUT 2000

bool wifiConnected = false;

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

  if(incoming.id >=1 && incoming.id <=3){
    ldr_values[incoming.id] = incoming.ldr;
    lastUpdate[incoming.id] = millis();
  }
}

// ===== SEND RELAY =====
void sendRelay(int node, bool state){
  cmd.id = node;
  cmd.relayCmd = state;
  esp_now_send(peers[node], (uint8_t*)&cmd, sizeof(cmd));
}

// ===== BLYNK CONTROL =====
BLYNK_WRITE(V1){ sendRelay(1, param.asInt()); }
BLYNK_WRITE(V2){ sendRelay(2, param.asInt()); }
BLYNK_WRITE(V3){ sendRelay(3, param.asInt()); }
BLYNK_WRITE(V4){
  digitalWrite(RELAY_PIN, param.asInt() ? RELAY_ON : RELAY_OFF);
}

// ===== SETUP =====
void setup() {
  Serial.begin(115200);

  SPI.begin(18,19,23,CS_PIN);
  pinMode(CS_PIN, OUTPUT);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(ALERT_LED, OUTPUT);
  digitalWrite(RELAY_PIN, RELAY_OFF);

  lcd.init();
  lcd.backlight();

  // ===== WIFI =====
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);

  lcd.print("Connecting...");

  unsigned long start = millis();

  while (millis() - start < WIFI_TIMEOUT) {
    if (WiFi.status() == WL_CONNECTED) {
      wifiConnected = true;
      break;
    }
    delay(500);
  }

  lcd.clear();

  int ch = 11; // fallback

  if (wifiConnected) {
    ch = WiFi.channel();

    lcd.print("WiFi OK");
    lcd.setCursor(0,1);
    lcd.print("CH:");
    lcd.print(ch);

    delay(1500);
    lcd.clear();

    Blynk.config(BLYNK_AUTH_TOKEN);
    Blynk.connect();

  } else {
    lcd.print("OFFLINE MODE");
    delay(1500);
    lcd.clear();
  }

  // ===== ESP-NOW =====
  esp_now_init();
  esp_now_register_recv_cb(onReceive);

  esp_now_peer_info_t peerInfo = {};
  peerInfo.channel = ch;

  for(int i=1;i<=3;i++){
    memcpy(peerInfo.peer_addr, peers[i], 6);
    esp_now_add_peer(&peerInfo);
  }
}

// ===== LOOP =====
void loop() {

  if (wifiConnected) Blynk.run();

  // NODE 4
  ldr_values[4] = readMCP3008(0);

  // TIMEOUT
  for(int i=1;i<=3;i++){
    if(millis() - lastUpdate[i] > TIMEOUT){
      ldr_values[i] = 0;
    }
  }

  // ===== BLYNK =====
  if (wifiConnected) {
    Blynk.virtualWrite(V5, ldr_values[1]);
    Blynk.virtualWrite(V6, ldr_values[2]);
    Blynk.virtualWrite(V7, ldr_values[3]);
    Blynk.virtualWrite(V8, ldr_values[4]);

    Blynk.virtualWrite(V9,  ldr_values[1] < THRESHOLD && ldr_values[1] > 0);
    Blynk.virtualWrite(V10, ldr_values[2] < THRESHOLD && ldr_values[2] > 0);
    Blynk.virtualWrite(V11, ldr_values[3] < THRESHOLD && ldr_values[3] > 0);
    Blynk.virtualWrite(V12, ldr_values[4] < THRESHOLD && ldr_values[4] > 0);
  }

  // LED vật lý
  digitalWrite(ALERT_LED, ldr_values[4] < THRESHOLD && ldr_values[4] > 0);

  // ===== LCD =====
  lcd.setCursor(0,0);
  lcd.print("1:"); lcd.print(ldr_values[1]); lcd.print("   ");
  lcd.setCursor(8,0);
  lcd.print("2:"); lcd.print(ldr_values[2]); lcd.print("   ");

  lcd.setCursor(0,1);
  lcd.print("3:"); lcd.print(ldr_values[3]); lcd.print("   ");
  lcd.setCursor(8,1);
  lcd.print("4:"); lcd.print(ldr_values[4]); lcd.print("   ");

  // ===== BLYNK STATUS =====
  lcd.setCursor(15,0);
  if (wifiConnected && Blynk.connected()) {
    lcd.print("1");
  } else {
    lcd.print("0");
  }

  delay(300);
}