#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <SPI.h>

// ===== CẤU HÌNH NODE =====
#define NODE_ID 1   // đổi thành 2 hoặc 3 cho các node khác

// ===== PIN =====
#define CS_PIN 5
#define RELAY_PIN 26
#define LED_PIN 25
#define THRESHOLD 100

#define RELAY_ON  LOW
#define RELAY_OFF HIGH

int wifi_channel = 6;
// ===== MAC MASTER =====
uint8_t masterAddress[] = {0x38, 0x18, 0x2B, 0xEA, 0x88, 0x30};

// ===== DATA =====
typedef struct {
  int id;
  int ldr;
} SensorData;

typedef struct {
  int id;
  bool relayCmd;
} ControlPacket;

SensorData data;
ControlPacket cmd;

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

// ===== NHẬN LỆNH RELAY =====
void onReceive(const uint8_t * mac, const uint8_t *incomingData, int len) {
  memcpy(&cmd, incomingData, sizeof(cmd));

  if (cmd.id == NODE_ID) {
    digitalWrite(RELAY_PIN, cmd.relayCmd ? RELAY_ON : RELAY_OFF);
  }
}

void setup() {
  Serial.begin(115200);

  // ===== SPI =====
  SPI.begin(18, 19, 23, CS_PIN);
  pinMode(CS_PIN, OUTPUT);

  // ===== IO =====
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);

  digitalWrite(RELAY_PIN, RELAY_OFF);
  digitalWrite(LED_PIN, LOW);

  // ===== WIFI =====
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  // ===== FIX CHANNEL = 11 (theo master) =====
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(wifi_channel, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  // ===== ESP-NOW =====
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }

  esp_now_register_recv_cb(onReceive);

  // ===== ADD MASTER =====
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, masterAddress, 6);
  peerInfo.channel = wifi_channel;   // cùng channel
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Add peer failed");
    return;
  }

  Serial.println("Slave ready");
}

void loop() {

  // ===== ĐỌC LDR =====
  int ldr = readMCP3008(0);

  // ===== LED AUTO =====
  digitalWrite(LED_PIN, (ldr > 0 && ldr < THRESHOLD));

  // ===== GỬI MASTER =====
  data.id = NODE_ID;
  data.ldr = ldr;

  esp_now_send(masterAddress, (uint8_t *)&data, sizeof(data));

  // ===== DEBUG =====
  Serial.print("Node ");
  Serial.print(NODE_ID);
  Serial.print(" LDR: ");
  Serial.println(ldr);

  delay(500);
}