// ESP WebSocket Client
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include <sensorShieldLib.h>

/* ## CLIENTS CREDENTIALS ### */
const char* ssid = "thomas32";
const char* password = "thomas32";
#define CLIENT_ID 2
#define PRINT_LOGS true
bool test_connexion = false;

/* ######### GPIOS ######### */
#define LIGHT_PIN A4
#define BUTTON_LEFT_PIN 39
#define BUTTON_RIGHT_PIN 21

/* ####### OCJETS ######### */
SensorShield board;
WiFiMulti WiFiMulti;
WebSocketsClient webSocket;

void webSocketEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      if(PRINT_LOGS) Serial.printf("[LOG] Disconnected!\n");
      break;

    case WStype_CONNECTED:
      if(PRINT_LOGS) Serial.printf("[LOG] Connected to url: %s\n", payload);
      break;

    case WStype_TEXT:
      {
        if(PRINT_LOGS) Serial.printf("[LOG] get text: %s\n", payload);
        JsonDocument doc;
        char raw[length];
        memcpy(raw, payload, length);
        DeserializationError error = deserializeJson(doc, raw);
        if (error) {
          Serial.print(F("[LOG] deserializeJson() failed: "));
          Serial.println(error.f_str());
        }
        else {
          int clientID = doc["clientID"];
          if(clientID != CLIENT_ID) {
            // do something if message from another client
            Serial.printf("%s\n", payload);
          }
        }
      }
      break;

    case WStype_BIN:
    case WStype_ERROR:
    case WStype_FRAGMENT_TEXT_START:
    case WStype_FRAGMENT_BIN_START:
    case WStype_FRAGMENT:
    case WStype_FRAGMENT_FIN:
      break;
  }
}

void setup() {
  Serial.begin(115200);

  // setup pin
  pinMode(BUTTON_LEFT_PIN, INPUT);
  pinMode(BUTTON_RIGHT_PIN, INPUT);

  // client prints its ID
  Serial.print("CLIENT_ID ");
  Serial.println(CLIENT_ID);

  // connect to wifi
  WiFiMulti.addAP(ssid, password);
  while (WiFiMulti.run() != WL_CONNECTED) {
    delay(100);
  }

  if(test_connexion == true){
    Serial.print("IP: ");      Serial.println(WiFi.localIP());
    Serial.print("Gateway: "); Serial.println(WiFi.gatewayIP());

    WiFiClient test;
    Serial.print("Test TCP 192.168.4.1:80 -> ");
    Serial.println(test.connect("192.168.4.1", 80, 3000) ? "OK" : "ECHEC");
    test.stop();
  }
 
  // server address, port and URL
  webSocket.begin("192.168.4.1", 80, "/");

  // event handler
  webSocket.onEvent(webSocketEvent);

  // try ever 5000 again if connection has failed
  webSocket.setReconnectInterval(5000);

}

void loop() {
  webSocket.loop();

  // board listen to all sensors attached
  // board.update();

  static unsigned long lastRead = 0;
  static int lastLight = -1000, lastLeft = -1, lastRight = -1;

  if (millis() - lastRead < 20) return;   // lecture toutes les 20 ms
  lastRead = millis();

  int light = analogRead(LIGHT_PIN);
  int left  = digitalRead(BUTTON_LEFT_PIN);
  int right = digitalRead(BUTTON_RIGHT_PIN);

  Serial.println("_------_");
  Serial.print(right);
  Serial.print(" ");
  Serial.print(left);
  Serial.print(" ");
  Serial.print(light);
  Serial.println();


  bool changed = abs(light - lastLight) > 50 || left != lastLeft || right != lastRight;
  if (!changed || !webSocket.isConnected()) return;

  lastLight = light; lastLeft = left; lastRight = right;

  JsonDocument doc;
  doc["clientID"] = CLIENT_ID;
  doc["light"] = light;
  doc["button_left"] = left;
  doc["button_right"] = right;

  String msg;
  serializeJson(doc, msg);
  webSocket.sendTXT(msg);
  Serial.println("[LOG] sent: " + msg);

}
