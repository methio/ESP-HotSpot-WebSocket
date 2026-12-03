#include <Arduino.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>


#define CLIENT_ID 3
#define PRINT_LOGS false

// credentials
const char* ssid = "thomas32";
const char* password = "thomas32";

// ---- piezos ----
const int NB_PIEZOS = 4;
const int PINS[NB_PIEZOS] = {13, 12, 27, 33};
const int MAX_PAS = 64;               // taille max d'une piste

// ---- état de la séquence (rempli par le message) ----
bool pat[NB_PIEZOS][MAX_PAS];         // pat[piezo][pas] : 1 = note jouée
int freq[NB_PIEZOS] = {0, 0, 0, 0};   // Hz
int nbPas = 8;
unsigned long dureePasMs = 125;
bool enLecture = false;
int pasCourant = 0;
unsigned long debutPas = 0;
bool coupe = false;            

WiFiMulti WiFiMulti;
WebSocketsClient webSocket;

void initPiezos() {
  for (int t = 0; t < NB_PIEZOS; t++) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttachChannel(PINS[t], 2000, 10, t * 2);
#else
    ledcSetup(t * 2, 2000, 10);
    ledcAttachPin(PINS[t], t * 2);
#endif
  }
}

void ton(int t, int f) {        
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWriteTone(PINS[t], f);
#else
  ledcWriteTone(t * 2, f);
#endif
}

void silence() {
  for (int t = 0; t < NB_PIEZOS; t++) ton(t, 0);
}

void jouerPas(int i) {
  for (int t = 0; t < NB_PIEZOS; t++) {
    ton(t, (pat[t][i] && freq[t] > 0) ? freq[t] : 0);
  }
  coupe = false;
}

void appliquerMessage(JsonDocument& doc) {
  int bpm = doc["bpm"] | 120;
  float duree = doc["dureePasMs"] | 0.0f;
  if (duree <= 0) duree = 15000.0f / bpm;
  dureePasMs = (unsigned long)(duree + 0.5f);
  if (dureePasMs < 10) dureePasMs = 10;

  int maxPas = 0;
  for (JsonObject piste : doc["pistes"].as<JsonArray>()) {
    int t = (piste["piezo"] | 0) - 1;              
    if (t < 0 || t >= NB_PIEZOS) continue;

    int f = piste["frequence"] | 0;
    freq[t] = constrain(f, 0, 20000);

    JsonArray pas = piste["pas"];
    int n = (int)pas.size();
    if (n > MAX_PAS) n = MAX_PAS;
    for (int i = 0; i < MAX_PAS; i++) {
      pat[t][i] = (i < n) && (pas[i].as<int>() == 1);
    }
    if (n > maxPas) maxPas = n;
  }
  if (maxPas > 0) nbPas = maxPas;
  if (pasCourant >= nbPas) pasCourant = 0;

  bool lecture = doc["lecture"] | false;
  if (lecture && !enLecture) {          // démarrage
    enLecture = true;
    pasCourant = 0;
    debutPas = millis();
    jouerPas(0);
  } else if (!lecture && enLecture) {   // arrêt
    enLecture = false;
    silence();
  }

  if(PRINT_LOGS) Serial.printf("[LOG] lecture=%d pas=%lums nbPas=%d\n", lecture, dureePasMs, nbPas);
}


void lireSequence() {
  if (!enLecture) return;

  unsigned long ecoule = millis() - debutPas;
  if (ecoule >= dureePasMs) {                       // nouveau pas
    debutPas += dureePasMs;
    pasCourant = (pasCourant + 1) % nbPas;
    jouerPas(pasCourant);
  } else if (!coupe && ecoule >= dureePasMs * 85 / 100) {
    // courte coupure avant un pas vide (les cases collées restent tenues)
    int suivant = (pasCourant + 1) % nbPas;
    for (int t = 0; t < NB_PIEZOS; t++) {
      if (!pat[t][suivant]) ton(t, 0);
    }
    coupe = true;
  }
}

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
        DeserializationError error = deserializeJson(doc, (const char*)payload, length);

        if (error) {
          Serial.print(F("[LOG] deserializeJson() failed: "));
          Serial.println(error.f_str());
        }
        else {
          int clientID = doc["clientID"];
          if(clientID != CLIENT_ID) {
            // message d'un autre client : on joue la séquence
            appliquerMessage(doc);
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
  Serial.print("CLIENT_ID ");
  Serial.println(CLIENT_ID);

  initPiezos();
  silence();

  WiFiMulti.addAP(ssid, password);

  //WiFi.disconnect();
  while (WiFiMulti.run() != WL_CONNECTED) {
    delay(100);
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
  lireSequence();
}