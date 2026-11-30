/*
 * ================================================================
 *  Arduino Nesso N1 - SUITE (verticale, KEY1 scorre le pagine)
 * ================================================================
 *  Schermo ST7789 1.14" 135x240 -> orientamento VERTICALE.
 *  Niente menu: KEY1 (BtnA) passa alla pagina successiva.
 *  KEY2 (BtnB) = azione della pagina corrente.
 *  Barra in alto su ogni pagina: ORA (sx) + BATTERIA (dx).
 *
 *  Pagine (in ordine, scorri con KEY1):
 *    0) COMPANION: occhioni che reagiscono al PC (app Desktop Companion via USB), in ORIZZONTALE.
 *                 KEY2 breve = vista (occhi/consumi/orologio), lungo = aggiorna o installa l'app
 *                 github.com/AndreaDp271/Companion-Robot  (vedi Companion.ino)
 *    1) DISEGNO : lavagna a dito, tavolozza colori. KEY2 = pulisci
 *    2) BOLLA   : livella a bolla / inclinometro. KEY2 = cambia modo
 *    3) WIFI    : KEY2 = vista: RETI (tocco = dettagli/misura), CANALI (canale consigliato),
 *                 MISURA (segnale dal vivo di una rete), CONNESSIONE (IP, ping, DNS, internet)
 *    4) LORA    : nodo Meshtastic EU_868 (default MediumFast). KEY2 = vista: CHAT (INVIA = frasi pronte),
 *                 NODI (nome, segnale, hop, batteria, distanza), RADIO (tocco = preset), RICERCA PRESET
 *    5) IR      : spegni/accendi TV multi-marca. KEY2 = commuta, tocco = invia
 *    6) TORCIA  : schermo chiaro. KEY2 = intensita' (tonalita', il backlight non si dima)
 *    7) CRONO   : cronometro. KEY2 = avvia/pausa, tocco = azzera
 *    8) GIOCO   : biglia controllata con l'inclinazione. KEY2 = reset
 *    9) MOUSE   : air-mouse BLE HID (si accoppia a Windows come mouse). KEY2 = click, tocco = blocca/sblocca puntatore
 *   10) GPS     : Quectel L80-M39 su UART (header 8 pin in alto). KEY2 = vista (stato/cielo/posizione/viaggio/torna al punto), tocco = ora dal GPS, 2 tocchi = azzera viaggio / salva punto
 *   11) METEO   : OpenWeatherMap via WIFI + posizione GPS. KEY2 = aggiorna
 *   12) SETUP   : KEY2 cicla ORA / BATTERIA / RISPARMIO / WIFI (config via BLE)
 *
 *  NB: KEY1/KEY2 sono su IO expander I2C -> presenti con debounce anti-glitch.
 *
 * ----------------------------------------------------------------
 *  LIBRERIE (Arduino IDE 2.0)
 *    Board: ArduinoNessoN1 (package M5Stack >= 3.2.5)
 *    M5Unified>=0.2.11, M5GFX>=0.2.17, RadioLib>=7.3.0,
 *    IRremoteESP8266>=2.8.6 (per ESP32-C6 usa una versione recente)
 *    NimBLE-Arduino (h2zero) -> per la pagina MOUSE (air-mouse BLE HID).
 *    L'ESP32-C6 supporta solo lo stack NimBLE (niente Bluedroid classico),
 *    quindi il mouse HID e' implementato qui a mano su NimBLEHIDDevice,
 *    senza dipendere dalla libreria "ESP32 BLE Mouse" di T-vK (incompatibile).
 *    TinyGPSPlus (Mikal Hart) -> per la pagina GPS (parsing NMEA).
 *    ArduinoJson (Benoit Blanchon) -> per la pagina METEO (parsing risposta OpenWeatherMap).
 *    Preferences, HTTPClient, WiFiClientSecure -> incluse nel core ESP32, nessuna installazione extra.
 *
 *  >>> Per NTP/METEO: metti qui SSID e password della rete di default <<<
 *      (possono anche essere sovrascritte via BLE dalla pagina SETUP > WIFI,
 *      senza dover ricompilare: vedi la sezione "CREDENZIALI WIFI" piu' sotto)
 *
 *  >>> GPS (Quectel L80-M39) sull'header di espansione a 8 pin in alto:
 *      GND (pin1) -> GND modulo | +3V3 OUT (pin7) -> VCC modulo
 *      GPIO07/D1  (pin3) -> RX ESP32  <- TX modulo
 *      GPIO02/D2  (pin4) -> TX ESP32  -> RX modulo
 *      Default modulo: 9600 baud, NMEA, 1 Hz.
 */
// Credenziali in secrets.h (escluso da Git: copia secrets.example.h in secrets.h e compila).
// Senza secrets.h lo sketch compila lo stesso: WiFi/meteo restano da configurare (via BLE).
#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID  ""
#define WIFI_PASS  ""
#define OWM_API_KEY ""
#endif
#define TZ_INFO    "CET-1CEST,M3.5.0,M10.5.0/3"   // ora legale Italia
#define FW_VERSION "1.6.0"   // riportata all'app Android "Nesso N1" (servizio BLE di controllo)

#include <M5Unified.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <RadioLib.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRutils.h>
#include <time.h>
#include <sys/time.h>
#include "mbedtls/aes.h"      // decifra/cifra i pacchetti Meshtastic (AES-CTR)
#include "mbedtls/base64.h"   // chiavi dei canali Meshtastic aggiunti dall'app
#include "esp_mac.h"          // node id Meshtastic dal MAC
#include "ping/ping_sock.h"   // ping del router/internet (pagina WIFI > CONNESSIONE)
#include "lwip/ip_addr.h"
// air-mouse: mouse BLE HID scritto direttamente su NimBLE-Arduino. La libreria
// "ESP32 BLE Mouse" di T-vK usa lo stack Bluedroid classico (BLEHIDDevice.h di
// esp32-BLE-Arduino) che NON esiste sull'ESP32-C6 (solo NimBLE) -> non compila.
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEHIDDevice.h>
#include <NimBLECharacteristic.h>
#include <TinyGPSPlus.h>   // parsing NMEA per la pagina GPS (Quectel L80-M39)

// ---- dimensioni schermo (verticale) ----
const int W = 135, H = 240, BAR_H = 22, PAL_H = 24;
#define COL_BG   0x10A2   // grigio bluastro scuro
#define COL_BAR  0x18C3
#define COL_PANEL  0x18E3   // pannelli / righe di lista
#define COL_ACCENT TFT_CYAN // accento: titolo, selezione, pagina attiva
#define COL_MUTED  0x6B4D   // testo secondario
#define COL_LINE   0x3186   // linee, griglie, indicatori spenti

M5Canvas canvas(&M5.Display);

// Struct in alto: l'IDE Arduino genera i prototipi in cima al file, quindi i tipi
// usati come parametri (TBtn, Btn) devono essere dichiarati prima di ogni funzione.
struct TBtn { int x, y, w, h; const char* lbl; uint16_t col; };
struct Btn  { bool raw=false, state=false; uint32_t t=0; };   // debounce pulsanti
// Meshtastic (pagina LORA): canali, nodi sentiti, messaggi
struct MChan { bool used; char name[13]; uint8_t key[32]; uint8_t keyLen; uint8_t hash; };
struct MNode {
  uint32_t id; char sname[5]; char lname[25];
  int16_t rssi; int8_t snr; int8_t hops; uint32_t heard;   // heard = millis()
  int8_t bat; float volt; bool pos; int32_t lat, lon; int32_t alt;
};
struct MMsg { uint32_t from, pid; time_t at; int16_t rssi; uint8_t ch; bool mine, relayed; String text; };
bool hit(const TBtn& b, int px, int py) { return px>=b.x && px<b.x+b.w && py>=b.y && py<b.y+b.h; }

// ---- pagine ----
// PG_COMP = Desktop Companion (occhioni che reagiscono al PC), vedi Companion.ino
void renderCompanion();
void companionPollSerial();
void companionKey(bool down);
void autoRotate(bool force);   // rotazione automatica con l'accelerometro (Companion.ino)
void rotLoad();
bool companionPcConnected();
bool companionPhoneLive();
void companionPhoneBeat();
void compParse(const String& line);
void compRotSet(char axis, int8_t v);
int  compRotSign(char axis);
enum { PG_COMP, PG_DRAW, PG_LEVEL, PG_WIFI, PG_LORA, PG_IR, PG_TORCH, PG_CRONO, PG_GAME, PG_MOUSE, PG_GPS, PG_WEATHER, PG_SETUP, PG_COUNT };
int page = PG_COMP;
const char* TITLE[] = { "COMPANION", "DISEGNO", "BOLLA", "WIFI", "LORA", "IR", "TORCIA", "CRONO", "GIOCO", "MOUSE", "GPS", "METEO", "SETUP" };

// ---- stato globali ----
bool touchPrev = false;
int  gLevel = -1; bool gChg = false;
uint32_t lastBlink = 0; bool ledOn = false;
void setLed(bool on){ M5.getIOExpander(1).digitalWrite(7, on ? false : true); }

// --- debounce robusto per KEY1/KEY2 (struct Btn dichiarata in cima) ---
// I pulsanti sono su un IO expander letto via I2C: i picchi di corrente RF di
// WiFi/LoRa possono far tornare una lettura sporca (spesso 0x00 = tutti premuti),
// generando un falso "premuto" che faceva avanzare la pagina da sola.
// Accetto il tasto solo se risulta premuto stabilmente per >= ms (filtra i glitch).
bool keyPressed(Btn& k, bool now, uint32_t ms){
  if(now != k.raw){ k.raw=now; k.t=millis(); }                 // cambio lettura: riavvia il timer
  if(k.state != k.raw && millis()-k.t >= ms){ k.state=k.raw; return k.state; } // confermato
  return false;                                                // true solo alla pressione confermata
}

// ---- BOLLA / INCLINOMETRO ----
int   levelMode = 0;        // 0 = bolla (piano), 1 = inclinometro (verticale)
bool  angTared = false;     // azzeramento attivo
float angOffset = 0;        // offset di tare
float lastAng = 0;          // ultimo angolo misurato (per il tare)
float sAx = 0, sAy = 0, sAz = 1;  // accelerazioni filtrate (smoothing)

// ---- DISEGNO ----
uint16_t penCols[] = { TFT_WHITE, TFT_RED, TFT_GREEN, TFT_BLUE, TFT_YELLOW, TFT_BLACK };
const int NPEN = 6;
int penIdx = 0, penR = 2;
int lastDX = -1, lastDY = -1;

// ---- WIFI ----
struct WNet { String ssid; int8_t rssi; uint8_t ch; uint8_t enc; uint8_t bssid[6]; };
#define MAX_WNETS 30
WNet wNets[MAX_WNETS];
int wifiN = -2;            // reti in wNets: -2 mai cercato, -1 scansione in corso

// ---- CREDENZIALI WIFI (sovrascrivibili via BLE, vedi SETUP > WIFI) ----
// Di default uso le WIFI_SSID/WIFI_PASS definite in cima al file. Se pero' e'
// stata salvata una rete diversa via BLE (memoria non volatile, sopravvive al
// riavvio), uso quella. Cosi' si puo' cambiare rete senza mai ricompilare.
Preferences wifiPrefs;
String gWifiSsid = WIFI_SSID;
String gWifiPass = WIFI_PASS;
void wifiCredsLoad(){
  wifiPrefs.begin("wifi", true);   // sola lettura
  String s = wifiPrefs.getString("ssid", "");
  String p = wifiPrefs.getString("pass", "");
  wifiPrefs.end();
  if (s.length() > 0){ gWifiSsid = s; gWifiPass = p; }
}
void wifiCredsSave(const String& ssid, const String& pass){
  wifiPrefs.begin("wifi", false);
  wifiPrefs.putString("ssid", ssid);
  wifiPrefs.putString("pass", pass);
  wifiPrefs.end();
  gWifiSsid = ssid; gWifiPass = pass;
}
void wifiCredsForget(){
  wifiPrefs.begin("wifi", false);
  wifiPrefs.clear();
  wifiPrefs.end();
  gWifiSsid = WIFI_SSID; gWifiPass = WIFI_PASS;
}

// ---- IMPOSTAZIONI DALL'APP (chiave OpenWeatherMap, posizione, timeout schermo) ----
// Scritte dall'app Android via BLE e salvate in memoria non volatile: la chiave
// OWM di secrets.h resta il default, la posizione del telefono sostituisce il fix
// GPS quando il modulo GPS non c'e'.
Preferences cfgPrefs;
String gOwmKey = OWM_API_KEY;
bool   gLocValid = false;
double gLocLat = 0, gLocLon = 0;
void cfgLoad(){
  cfgPrefs.begin("cfg", true);
  String k = cfgPrefs.getString("owm", "");
  if (k.length() > 0) gOwmKey = k;
  gLocValid = cfgPrefs.getBool("loc", false);
  gLocLat = cfgPrefs.getDouble("lat", 0);
  gLocLon = cfgPrefs.getDouble("lon", 0);
  cfgPrefs.end();
}
void cfgSaveOwm(const String& k){
  cfgPrefs.begin("cfg", false); cfgPrefs.putString("owm", k); cfgPrefs.end();
  gOwmKey = k.length() ? k : String(OWM_API_KEY);
}
void cfgSaveLoc(double lat, double lon){
  cfgPrefs.begin("cfg", false);
  cfgPrefs.putBool("loc", true); cfgPrefs.putDouble("lat", lat); cfgPrefs.putDouble("lon", lon);
  cfgPrefs.end();
  gLocValid = true; gLocLat = lat; gLocLon = lon;
}

// ---- LoRa SX1262 + Meshtastic (EU_868) ----
// Il Nesso e' un nodo Meshtastic "leggero": riceve e decodifica (testo, NodeInfo,
// posizione, telemetria) e trasmette messaggi di testo e la propria NodeInfo.
// Non ripete i pacchetti degli altri (non fa da router).
#define LORA_MOSI 21
#define LORA_MISO 22
#define LORA_SCK  20
#define LORA_IRQ  15
#define LORA_CS   23
#define LORA_BUSY 19
SX1262 radio = new Module(LORA_CS, LORA_IRQ, RADIOLIB_NC, LORA_BUSY);

// Preset Meshtastic validi in EU_868 (869.4-869.65 MHz, 250 kHz): con BW 250 c'e' un
// solo slot (869.525), con BW 125 due slot scelti dall'hash djb2 del nome del preset.
// "name" e' anche il nome del canale primario di default (entra nell'hash del canale).
struct Preset { const char* name; float bw; uint8_t sf; uint8_t cr; };
Preset PRESETS[] = {
  {"MediumFast", 250.0,  9, 5},
  {"LongFast",   250.0, 11, 5},
  {"MediumSlow", 250.0, 10, 5},
  {"ShortFast",  250.0,  7, 5},
  {"ShortSlow",  250.0,  8, 5},
  {"LongMod",    125.0, 11, 8},
  {"LongSlow",   125.0, 12, 8},
};
const int NUM_PRESETS = 7;
int presetIdx = 0;              // default MediumFast (mesh del Veneto); salvato in memoria
float curFreq = 869.525;
const uint8_t MESH_SYNC = 0x2B; const uint16_t MESH_PRE = 16;
const int LORA_TX_DBM = 20;     // EU 869.4-869.65: fino a 27 dBm ERP, l'SX1262 arriva a 22
bool loraReady = false, loraOk = false;
volatile bool rxFlag = false;
uint32_t pktTot = 0, pktCrc = 0, pktOther = 0, pktMsg = 0;
long lastRssi = 0; float lastSnr = 0;
uint32_t loraKeepUntil = 0;     // l'app tiene acceso l'ascolto anche fuori dalla pagina LORA
bool scanRun = false;           // ricerca automatica del preset in corso (pagina LORA > RICERCA)
bool loraBg(){ return scanRun || (int32_t)(loraKeepUntil - millis()) > 0; }

float presetFreq(int idx){
  Preset& p = PRESETS[idx];
  int slots = (int)(250.0f / p.bw); if (slots < 1) slots = 1;
  uint32_t h = 5381; for (const char* c = p.name; *c; c++) h = ((h << 5) + h) + (uint8_t)*c;   // djb2
  int ch = h % slots;
  return 869.4f + p.bw / 2000.0f + ch * p.bw / 1000.0f;
}

// ---- canali: 0 = primario di default (nome del preset, chiave AQ==), 1..3 = aggiunti dall'app ----
const uint8_t MESH_DEFAULT_KEY[16] = {0xd4,0xf1,0xbb,0x3a,0x20,0x29,0x07,0x59,0xf0,0xbc,0xff,0xab,0xcf,0x4e,0x69,0x01};
#define MAX_MCH 4
MChan mch[MAX_MCH];
int sendCh = 0;                 // canale su cui trasmettere
Preferences meshPrefs;

uint8_t xorHash(const uint8_t* p, size_t n){ uint8_t c = 0; for (size_t i = 0; i < n; i++) c ^= p[i]; return c; }
void chanHash(MChan& c){ c.hash = xorHash((const uint8_t*)c.name, strlen(c.name)) ^ xorHash(c.key, c.keyLen); }
// PSK come in Meshtastic: 0 byte = nessuna cifratura, 1 byte = chiave di default n-esima, 16/32 = AES
bool chanSetKey(MChan& c, const uint8_t* psk, size_t n){
  if (n == 1){ memcpy(c.key, MESH_DEFAULT_KEY, 16); c.key[15] += psk[0] - 1; c.keyLen = 16; }
  else if (n == 16 || n == 32){ memcpy(c.key, psk, n); c.keyLen = n; }
  else if (n == 0){ c.keyLen = 0; }
  else return false;
  return true;
}
void chanDefault(){
  MChan& c = mch[0]; c.used = true;
  strncpy(c.name, PRESETS[presetIdx].name, sizeof(c.name) - 1); c.name[sizeof(c.name) - 1] = 0;
  memcpy(c.key, MESH_DEFAULT_KEY, 16); c.keyLen = 16; chanHash(c);
}
void meshLoadCfg(){
  meshPrefs.begin("mesh", true);
  presetIdx = constrain(meshPrefs.getInt("preset", 0), 0, NUM_PRESETS - 1);
  sendCh = meshPrefs.getInt("sendch", 0);
  for (int i = 1; i < MAX_MCH; i++){
    char k[8]; snprintf(k, sizeof(k), "ch%d", i);
    MChan& c = mch[i]; c.used = false;
    if (meshPrefs.getBytesLength(k) == sizeof(MChan)) meshPrefs.getBytes(k, &c, sizeof(MChan));
  }
  meshPrefs.end();
  chanDefault();
  if (sendCh < 0 || sendCh >= MAX_MCH || !mch[sendCh].used) sendCh = 0;
}
void meshSaveChan(int i){
  char k[8]; snprintf(k, sizeof(k), "ch%d", i);
  meshPrefs.begin("mesh", false);
  if (mch[i].used) meshPrefs.putBytes(k, &mch[i], sizeof(MChan)); else meshPrefs.remove(k);
  meshPrefs.putInt("sendch", sendCh);
  meshPrefs.end();
}
void meshSavePreset(){ meshPrefs.begin("mesh", false); meshPrefs.putInt("preset", presetIdx); meshPrefs.end(); }

// ---- chi sono io ----
uint32_t myNodeId = 0;
char myLong[25] = "", myShort[5] = "";
void meshIdentity(){
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA);
  myNodeId = ((uint32_t)mac[2] << 24) | ((uint32_t)mac[3] << 16) | ((uint32_t)mac[4] << 8) | mac[5];
  meshPrefs.begin("mesh", true);
  String l = meshPrefs.getString("long", ""), s = meshPrefs.getString("short", "");
  meshPrefs.end();
  if (l.length()) strncpy(myLong, l.c_str(), 24); else snprintf(myLong, sizeof(myLong), "Nesso N1 %04x", (unsigned)(myNodeId & 0xFFFF));
  if (s.length()) strncpy(myShort, s.c_str(), 4); else snprintf(myShort, sizeof(myShort), "N%03x", (unsigned)(myNodeId & 0xFFF));
}

// ---- nodi sentiti ----
#define MAX_MNODES 40
MNode mnodes[MAX_MNODES]; int mnodeN = 0;
MNode* nodeGet(uint32_t id, bool create){
  for (int i = 0; i < mnodeN; i++) if (mnodes[i].id == id) return &mnodes[i];
  if (!create) return nullptr;
  int i = mnodeN;
  if (mnodeN < MAX_MNODES) mnodeN++;
  else { i = 0; for (int k = 1; k < MAX_MNODES; k++) if (mnodes[k].heard < mnodes[i].heard) i = k; }   // via il piu' vecchio
  MNode& n = mnodes[i]; memset(&n, 0, sizeof(n)); n.id = id; n.bat = -1; n.hops = -1;
  snprintf(n.sname, sizeof(n.sname), "%04x", (unsigned)(id & 0xFFFF));
  return &n;
}
String nodeName(uint32_t id){
  if (id == myNodeId) return String(myShort);
  MNode* n = nodeGet(id, false);
  if (n) return String(n->sname);
  char b[10]; snprintf(b, sizeof(b), "!%04x", (unsigned)(id & 0xFFFF)); return String(b);
}

// ---- messaggi (chat) ----
#define MAX_MMSG 24
MMsg mmsgs[MAX_MMSG]; int mmsgN = 0;     // mmsgs[0] = il piu' recente
void msgAdd(uint32_t from, uint32_t pid, uint8_t ch, int rssi, bool mine, const String& text){
  for (int i = min(mmsgN, MAX_MMSG - 1); i > 0; i--) mmsgs[i] = mmsgs[i - 1];
  if (mmsgN < MAX_MMSG) mmsgN++;
  MMsg& m = mmsgs[0];
  m.from = from; m.pid = pid; m.at = time(nullptr); m.rssi = rssi; m.ch = ch; m.mine = mine; m.relayed = false; m.text = text;
}

// ---- protobuf minimo ----
bool pbVarint(const uint8_t* d, size_t len, size_t& i, uint64_t& v){
  v = 0; int s = 0;
  while (i < len && s < 64){ uint8_t b = d[i++]; v |= (uint64_t)(b & 0x7f) << s; s += 7; if (!(b & 0x80)) return true; }
  return false;
}
// prossimo campo: per wt 0 il valore in v, per wt 2 i byte in p/plen, per wt 5 i 4 byte in v
bool pbNext(const uint8_t* d, size_t len, size_t& i, uint32_t& field, uint8_t& wt, uint64_t& v, const uint8_t*& p, uint32_t& plen){
  if (i >= len) return false;
  uint64_t tag; if (!pbVarint(d, len, i, tag)) return false;
  field = tag >> 3; wt = tag & 7;
  if (wt == 0) return pbVarint(d, len, i, v);
  if (wt == 2){ uint64_t l; if (!pbVarint(d, len, i, l) || i + l > len) return false; p = d + i; plen = l; i += l; return true; }
  if (wt == 5){ if (i + 4 > len) return false; v = d[i] | (d[i+1] << 8) | (d[i+2] << 16) | ((uint32_t)d[i+3] << 24); i += 4; return true; }
  if (wt == 1){ if (i + 8 > len) return false; i += 8; return true; }
  return false;
}
void pbCopyStr(const uint8_t* p, uint32_t n, char* out, size_t cap){
  size_t k = n < cap - 1 ? n : cap - 1; memcpy(out, p, k); out[k] = 0;
}

// ---- cifratura (AES-CTR, nonce = id pacchetto + mittente) ----
bool meshCrypt(const MChan& c, const uint8_t* in, size_t len, uint32_t from, uint32_t pid, uint8_t* out){
  if (c.keyLen == 0){ memcpy(out, in, len); return true; }
  uint8_t nonce[16]; memset(nonce, 0, 16);
  memcpy(nonce, &pid, 4); memcpy(nonce + 8, &from, 4);
  mbedtls_aes_context ctx; mbedtls_aes_init(&ctx);
  if (mbedtls_aes_setkey_enc(&ctx, c.key, c.keyLen * 8) != 0){ mbedtls_aes_free(&ctx); return false; }
  size_t off = 0; uint8_t stream[16] = {0};
  int r = mbedtls_aes_crypt_ctr(&ctx, len, &off, nonce, stream, in, out);
  mbedtls_aes_free(&ctx);
  return r == 0;
}

void appEvt(const String& s);
bool appLoraWatching();
void appLoraPushNode(const MNode& n);
void appLoraPushMsg(const MMsg& m);
bool appLoraCmd(const String& c, String* f, int n);

// pacchetto decifrato: Data { 1 portnum, 2 payload, ... }
bool meshHandleData(const uint8_t* d, size_t len, uint32_t from, uint32_t pid, uint8_t ch, int rssi, MNode* node){
  size_t i = 0; uint32_t f, plen = 0; uint8_t wt; uint64_t v; const uint8_t* p = nullptr;
  int port = -1; const uint8_t* pay = nullptr; uint32_t payLen = 0;
  while (pbNext(d, len, i, f, wt, v, p, plen)){
    if (f == 1 && wt == 0) port = v;
    else if (f == 2 && wt == 2){ pay = p; payLen = plen; }
  }
  if (port < 0 || i != len) return false;   // non e' un Data valido: chiave sbagliata
  if (port == 1 && pay){                     // TEXT_MESSAGE_APP
    String t; for (uint32_t k = 0; k < payLen && k < 200; k++) t += (char)pay[k];
    msgAdd(from, pid, ch, rssi, false, t); pktMsg++;
    M5.Speaker.tone(2600, 40);
    if (appLoraWatching()) appLoraPushMsg(mmsgs[0]);
  } else if (port == 4 && pay){              // NODEINFO_APP: User
    size_t k = 0;
    while (pbNext(pay, payLen, k, f, wt, v, p, plen)){
      if (f == 2 && wt == 2) pbCopyStr(p, plen, node->lname, sizeof(node->lname));
      else if (f == 3 && wt == 2) pbCopyStr(p, plen, node->sname, sizeof(node->sname));
    }
  } else if (port == 3 && pay){              // POSITION_APP
    size_t k = 0; bool la = false, lo = false;
    while (pbNext(pay, payLen, k, f, wt, v, p, plen)){
      if (f == 1 && (wt == 5 || wt == 0)){ node->lat = (int32_t)v; la = true; }
      else if (f == 2 && (wt == 5 || wt == 0)){ node->lon = (int32_t)v; lo = true; }
      else if (f == 3 && wt == 0) node->alt = (int32_t)v;
    }
    if (la && lo && (node->lat || node->lon)) node->pos = true;
  } else if (port == 67 && pay){             // TELEMETRY_APP: device_metrics
    size_t k = 0;
    while (pbNext(pay, payLen, k, f, wt, v, p, plen)){
      if (f == 2 && wt == 2){
        size_t q = 0; uint32_t f2, l2; uint8_t w2; uint64_t v2; const uint8_t* p2;
        while (pbNext(p, plen, q, f2, w2, v2, p2, l2)){
          if (f2 == 1 && w2 == 0) node->bat = v2 > 100 ? 101 : (int8_t)v2;   // 101 = alimentato
          else if (f2 == 2 && w2 == 5){ uint32_t u = v2; float fl; memcpy(&fl, &u, 4); node->volt = fl; }
        }
      }
    }
  }
  return true;
}

#if defined(ESP32)
ICACHE_RAM_ATTR
#endif
void setRxFlag(){ rxFlag = true; }

void applyPreset(int idx){
  presetIdx = idx; Preset& p = PRESETS[idx]; curFreq = presetFreq(idx);
  int st = radio.begin(curFreq, p.bw, p.sf, p.cr, MESH_SYNC, LORA_TX_DBM, MESH_PRE, 3.0, true);
  loraOk = (st == RADIOLIB_ERR_NONE);
  Serial.printf("[LoRa] %s %.4f -> %d\n", p.name, curFreq, st);
  chanDefault();   // il canale primario di default prende il nome del preset
  if (loraOk){ radio.setCRC(true); radio.setPacketReceivedAction(setRxFlag); radio.startReceive(); }
}
void loraInit(){
  if (loraReady) return;
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);
  auto& ioe = M5.getIOExpander(0);
  ioe.digitalWrite(7,false); delay(100); ioe.digitalWrite(7,true); delay(100);
  ioe.digitalWrite(5,true); ioe.digitalWrite(6,true);   // LNA + switch antenna
  applyPreset(presetIdx);
  loraReady = true;
}
void loraResetStats(){ pktTot = pktCrc = pktOther = pktMsg = 0; lastRssi = 0; lastSnr = 0; }

// ---- statistiche per la ricerca automatica del preset ----
int scanPkts[NUM_PRESETS]; int scanBest[NUM_PRESETS];

void handleLoraRx(){
  if (!loraReady || !rxFlag) return;
  rxFlag = false;
  uint8_t buf[256]; size_t len = radio.getPacketLength(); if (len > sizeof(buf)) len = sizeof(buf);
  int st = radio.readData(buf, len);
  if (st == RADIOLIB_ERR_CRC_MISMATCH){ pktCrc++; return; }
  if (st != RADIOLIB_ERR_NONE || len < 16) return;
  pktTot++; lastRssi = (long)radio.getRSSI(); lastSnr = radio.getSNR();
  scanPkts[presetIdx]++; if (lastRssi > scanBest[presetIdx] || scanPkts[presetIdx] == 1) scanBest[presetIdx] = lastRssi;
  uint32_t from = buf[4] | (buf[5] << 8) | (buf[6] << 16) | ((uint32_t)buf[7] << 24);
  uint32_t pid  = buf[8] | (buf[9] << 8) | (buf[10] << 16) | ((uint32_t)buf[11] << 24);
  uint8_t flags = buf[12], chHash = buf[13];
  int hopLimit = flags & 7, hopStart = (flags >> 5) & 7;
  if (from == myNodeId){   // un altro nodo ha ripetuto un mio pacchetto: la mesh l'ha ricevuto
    for (int i = 0; i < mmsgN; i++) if (mmsgs[i].mine && mmsgs[i].pid == pid){ mmsgs[i].relayed = true; if (appLoraWatching()) appLoraPushMsg(mmsgs[i]); }
    return;
  }
  MNode* n = nodeGet(from, true);
  n->heard = millis(); n->rssi = lastRssi; n->snr = (int8_t)lastSnr;
  n->hops = hopStart ? hopStart - hopLimit : -1;
  size_t plen = len - 16; uint8_t dec[240]; if (plen > sizeof(dec)) plen = sizeof(dec);
  bool ok = false;
  for (int c = 0; c < MAX_MCH && !ok; c++){
    if (!mch[c].used || mch[c].hash != chHash) continue;
    if (meshCrypt(mch[c], buf + 16, plen, from, pid, dec)) ok = meshHandleData(dec, plen, from, pid, c, lastRssi, n);
  }
  if (!ok) pktOther++;   // canale che non conosco (o messaggio privato)
  if (appLoraWatching()) appLoraPushNode(*n);
  Serial.printf("[LoRa] len=%u RSSI=%ld SNR=%.1f from=!%08lx ch=%02x %s\n", (unsigned)len, lastRssi, lastSnr, (unsigned long)from, chHash, ok ? "ok" : "?");
}

// ---- trasmissione (duty cycle EU: 10% su un'ora) ----
#define MAX_TXLOG 40
uint32_t txAt[MAX_TXLOG], txUs[MAX_TXLOG]; int txN = 0;
uint32_t airtimeHourMs(){
  uint32_t s = 0, now = millis();
  for (int i = 0; i < txN; i++) if (now - txAt[i] < 3600000UL) s += txUs[i] / 1000;
  return s;
}
float dutyPct(){ return airtimeHourMs() / 36000.0f; }
uint32_t lastNodeInfoTx = 0;
const char* loraTxErr = "";

bool meshSendRaw(int ch, uint32_t pid, const uint8_t* data, size_t dlen){
  if (!loraReady) loraInit();
  if (!loraOk){ loraTxErr = "radio LoRa KO"; return false; }
  uint8_t pkt[256];
  if (16 + dlen > sizeof(pkt)){ loraTxErr = "troppo lungo"; return false; }
  uint32_t dest = 0xFFFFFFFF;
  memcpy(pkt, &dest, 4); memcpy(pkt + 4, &myNodeId, 4); memcpy(pkt + 8, &pid, 4);
  pkt[12] = 3 | (3 << 5);            // hop_limit 3, hop_start 3, niente ack
  pkt[13] = mch[ch].hash;
  pkt[14] = 0;                       // next_hop
  pkt[15] = myNodeId & 0xFF;         // relay_node
  if (!meshCrypt(mch[ch], data, dlen, myNodeId, pid, pkt + 16)){ loraTxErr = "cifratura"; return false; }
  size_t len = 16 + dlen;
  uint32_t us = radio.getTimeOnAir(len);
  if (airtimeHourMs() + us / 1000 > 360000UL){ loraTxErr = "limite 10% EU raggiunto"; return false; }
  radio.clearPacketReceivedAction();
  int st = radio.transmit(pkt, len);
  radio.setPacketReceivedAction(setRxFlag); rxFlag = false; radio.startReceive();
  if (st != RADIOLIB_ERR_NONE){ loraTxErr = "errore radio"; return false; }
  if (txN == MAX_TXLOG){ memmove(txAt, txAt + 1, (MAX_TXLOG - 1) * 4); memmove(txUs, txUs + 1, (MAX_TXLOG - 1) * 4); txN--; }
  txAt[txN] = millis(); txUs[txN] = us; txN++;
  loraTxErr = "";
  return true;
}
// Data { portnum, payload } + bitfield ok_to_mqtt=0 (niente MQTT)
size_t meshData(uint8_t* out, int port, const uint8_t* pay, size_t plen){
  size_t i = 0;
  out[i++] = 0x08; out[i++] = port;
  out[i++] = 0x12;
  if (plen > 127){ out[i++] = (plen & 0x7F) | 0x80; out[i++] = plen >> 7; } else out[i++] = plen;   // lunghezza varint
  memcpy(out + i, pay, plen); i += plen;
  return i;
}
bool meshSendNodeInfo(){
  uint8_t u[80]; size_t k = 0;
  char id[11]; snprintf(id, sizeof(id), "!%08lx", (unsigned long)myNodeId);
  auto str = [&](uint8_t field, const char* s){ size_t l = strlen(s); u[k++] = (field << 3) | 2; u[k++] = l; memcpy(u + k, s, l); k += l; };
  str(1, id); str(2, myLong); str(3, myShort);
  u[k++] = (5 << 3); u[k++] = 0xFF; u[k++] = 0x01;     // hw_model = PRIVATE_HW (255)
  uint8_t d[120]; size_t dl = meshData(d, 4, u, k);
  bool ok = meshSendRaw(0, esp_random(), d, dl);
  if (ok) lastNodeInfoTx = millis();
  return ok;
}
bool meshSendText(int ch, const String& text){
  if (ch < 0 || ch >= MAX_MCH || !mch[ch].used) ch = 0;
  // la prima volta (e poi ogni 3 ore) mi presento, cosi' gli altri vedono il mio nome
  if (!lastNodeInfoTx || millis() - lastNodeInfoTx > 3 * 3600000UL){ meshSendNodeInfo(); delay(300); }
  String t = text.substring(0, 200);
  uint8_t d[230]; size_t dl = meshData(d, 1, (const uint8_t*)t.c_str(), t.length());
  uint32_t pid = esp_random();
  if (!meshSendRaw(ch, pid, d, dl)) return false;
  msgAdd(myNodeId, pid, ch, 0, true, t);
  if (appLoraWatching()) appLoraPushMsg(mmsgs[0]);
  return true;
}

// ---- IR (spegni/accendi TV multi-marca) ----
const uint16_t IR_TX = 9;        // LED IR onboard (GPIO9, datasheet Nesso N1)
IRsend irsend(IR_TX);
bool irReady = false;
int  irMode = 0;                 // 0 = spegni, 1 = accendi (KEY2 commuta)
const char* irState = "pronto"; uint32_t irMsg = 0;
void irInit(){
  if (irReady) return;
  irsend.begin(); irReady = true;   // l'IR e' sul GPIO9, non serve il 5V di Port.A
}
void irTvOff(){
  irsend.sendSAMSUNG(0xE0E040BF, 32);         delay(50);  // Samsung (power toggle)
  irsend.sendNEC(0x20DF10EF, 32);             delay(50);  // LG (power toggle)
  irsend.sendSony(0xA90, 12);                 delay(50);  // Sony 12bit
  irsend.sendSony(0xA90, 15);                 delay(50);  // Sony 15bit
  irsend.sendPanasonic64(0x40040100BCBD, 48); delay(50);  // Panasonic
  irsend.sendNEC(0x57E3E817, 32);             delay(50);  // Hisense/varie
}
void irTvOn(){
  irsend.sendSAMSUNG(0xE0E09966, 32);         delay(50);  // Samsung ON discreto
  irsend.sendNEC(0x20DF23DC, 32);             delay(50);  // LG ON discreto
  irsend.sendSony(0xA90, 12);                 delay(50);  // Sony (toggle)
  irsend.sendSony(0xA90, 15);                 delay(50);
  irsend.sendPanasonic64(0x40040100BCBD, 48); delay(50);  // Panasonic (toggle)
  irsend.sendNEC(0x57E3E817, 32);             delay(50);  // varie (toggle)
}

// ---- GPS (Quectel L80-M39, NMEA su UART) ----
// Collegato all'header di espansione a 8 pin in alto: GPIO07(D1)=RX ESP32,
// GPIO02(D2)=TX ESP32, alimentazione da +3V3 OUT / GND. Uso una UART hardware
// dedicata (Serial1) cosi' non tocco la Serial USB di debug.
#define GPS_RX_PIN 7   // ESP32 RX <- TX del modulo GPS
#define GPS_TX_PIN 2   // ESP32 TX -> RX del modulo GPS
#define GPS_BAUD   9600
HardwareSerial gpsSerial(1);
TinyGPSPlus gps;
// Il fix-type (1=nessuno, 2=2D, 3=3D) e PDOP/VDOP vengono dalla frase GSA, che
// TinyGPS++ non decodifica di default -> la leggo "a mano" con TinyGPSCustom.
// Registro sia il prefisso GP che GN perche' un modulo multi-GNSS (come
// l'L80-M39, GPS+GLONASS) puo' usare l'uno o l'altro a seconda della config.
TinyGPSCustom gsaFixP(gps, "GPGSA", 2),  gsaFixN(gps, "GNGSA", 2);
TinyGPSCustom gsaPdopP(gps, "GPGSA", 15), gsaPdopN(gps, "GNGSA", 15);
TinyGPSCustom gsaVdopP(gps, "GPGSA", 17), gsaVdopN(gps, "GNGSA", 17);
bool     gpsReady = false;
uint32_t gpsLastChar = 0;    // millis() dell'ultimo byte ricevuto -> "modulo collegato?"
uint32_t gpsCharCount = 0;
enum { GV_STAT, GV_SKY, GV_POS, GV_TRIP, GV_HOME };   // viste della pagina GPS (KEY2)
int      gpsView = GV_STAT;
const int GPS_VIEWS = 5;
uint32_t gpsStreamUntil = 0;   // fino a quando mandare la posizione all'app (comando "gps")
const char* GPS_VIEW_NAME[] = { "STATO", "CIELO", "POSIZIONE", "VIAGGIO", "TORNA AL PUNTO" };

// ---- satelliti in vista (frasi GSV) e usati nel fix (frasi GSA) ----
// TinyGPS++ non da' l'elenco dei satelliti: leggo io le righe NMEA mentre passano
// (stesso flusso dato a gps.encode), controllo il checksum e tengo una tabellina.
#define MAX_SATS 40
struct GSat { uint8_t sys; uint8_t prn; int8_t el; int16_t az; int8_t snr; bool used; uint32_t seen; };
GSat gSats[MAX_SATS]; int gSatN = 0;
uint8_t  gUsed[24]; int gUsedN = 0; uint32_t gUsedAt = 0;   // PRN usati (GSA, anche piu' frasi di fila)
char     nmeaBuf[100]; int nmeaLen = 0;
const char* SYS_NAME[] = { "GPS", "GLONASS", "Galileo", "BeiDou", "altro" };
const uint16_t SYS_COL[] = { 0x5DDF, 0xFD20, 0x87F0, 0xF81F, 0xBDF7 };

int nmeaSys(const char* tk){   // "GP" "GL" "GA" "GB"/"BD" ...
  if (tk[0]=='G' && tk[1]=='P') return 0;
  if (tk[0]=='G' && tk[1]=='L') return 1;
  if (tk[0]=='G' && tk[1]=='A') return 2;
  if ((tk[0]=='G' && tk[1]=='B') || (tk[0]=='B' && tk[1]=='D')) return 3;
  return 4;
}
// spezza la riga (senza '$' e checksum) nei campi separati da virgola; i campi vuoti restano ""
int nmeaFields(char* s, char* f[], int maxF){
  int n = 0; f[n++] = s;
  for (char* p = s; *p && n < maxF; p++) if (*p == ','){ *p = 0; f[n++] = p + 1; }
  return n;
}
void gsvSat(int sys, int prn, const char* el, const char* az, const char* snr){
  if (prn <= 0) return;
  int i = 0;
  while (i < gSatN && !(gSats[i].sys == sys && gSats[i].prn == prn)) i++;
  if (i == gSatN){
    if (gSatN < MAX_SATS) gSatN++;
    else {   // tabella piena: rimpiazzo il piu' vecchio
      i = 0; for (int k = 1; k < MAX_SATS; k++) if (gSats[k].seen < gSats[i].seen) i = k;
    }
    gSats[i].sys = sys; gSats[i].prn = prn;
  }
  gSats[i].el  = *el  ? atoi(el)  : -1;
  gSats[i].az  = *az  ? atoi(az)  : -1;
  gSats[i].snr = *snr ? atoi(snr) : -1;
  gSats[i].seen = millis();
}
void nmeaLine(char* line){   // line = "GPGSV,3,1,11,..." (checksum gia' verificato e tolto)
  if (strlen(line) < 6) return;
  const char* type = line + 2;
  char* f[24]; int n = nmeaFields(line, f, 24);
  if (!strncmp(type, "GSV", 3)){
    int sys = nmeaSys(line);
    // campi: 1 tot frasi, 2 n. frase, 3 sat in vista, poi 4 blocchi PRN,elev,azimut,SNR
    for (int b = 4; b + 3 < n && b <= 16; b += 4) gsvSat(sys, atoi(f[b]), f[b+1], f[b+2], f[b+3]);
  } else if (!strncmp(type, "GSA", 3)){
    if (millis() - gUsedAt > 600) gUsedN = 0;   // nuova raffica di GSA (una al secondo)
    gUsedAt = millis();
    for (int k = 3; k <= 14 && k < n; k++){
      int prn = atoi(f[k]);
      if (prn > 0 && gUsedN < 24) gUsed[gUsedN++] = prn;
    }
  }
}
void nmeaFeed(char c){
  if (c == '$'){ nmeaLen = 0; return; }
  if (c == '\r') return;
  if (c == '\n'){
    nmeaBuf[nmeaLen] = 0;
    char* star = strchr(nmeaBuf, '*');
    if (star && nmeaLen > 3){
      uint8_t cs = 0; for (char* p = nmeaBuf; p < star; p++) cs ^= (uint8_t)*p;
      if ((uint8_t)strtol(star + 1, nullptr, 16) == cs){ *star = 0; nmeaLine(nmeaBuf); }
    }
    nmeaLen = 0; return;
  }
  if (nmeaLen < (int)sizeof(nmeaBuf) - 1) nmeaBuf[nmeaLen++] = c; else nmeaLen = 0;
}
bool satUsed(int prn){
  if (millis() - gUsedAt > 3000) return false;
  for (int i = 0; i < gUsedN; i++) if (gUsed[i] == prn) return true;
  return false;
}
void satPrune(){   // via i satelliti non piu' annunciati da 8 s
  int j = 0;
  for (int i = 0; i < gSatN; i++) if (millis() - gSats[i].seen < 8000) gSats[j++] = gSats[i];
  gSatN = j;
}
int satUsedCount(){ int c = 0; for (int i = 0; i < gSatN; i++) if (satUsed(gSats[i].prn)) c++; return c; }

// ---- viaggio (contachilometri) ----
// Sommo la distanza tra un fix e il successivo solo se il fix e' buono (HDOP < 5)
// e mi sto muovendo (> 2 km/h): da fermo il GPS "balla" di qualche metro e gonfierebbe il totale.
double   tripKm = 0, tripLat = 0, tripLon = 0;
bool     tripHave = false;
float    tripMaxKmh = 0;
uint32_t tripMoveMs = 0, tripLastMs = 0;
void tripReset(){ tripKm = 0; tripHave = false; tripMaxKmh = 0; tripMoveMs = 0; tripLastMs = 0; }
void tripUpdate(){
  if (!gps.location.isValid() || gps.location.age() > 2500) return;
  if (gps.hdop.isValid() && gps.hdop.hdop() > 5.0) return;
  double la = gps.location.lat(), lo = gps.location.lng();
  float kmh = gps.speed.isValid() ? gps.speed.kmph() : 0;
  uint32_t now = millis();
  if (kmh > 2.0f){
    if (tripHave){
      double d = TinyGPSPlus::distanceBetween(tripLat, tripLon, la, lo);
      if (d < 500) tripKm += d / 1000.0;           // salti assurdi (fix perso e ritrovato) non contano
      if (tripLastMs && now - tripLastMs < 5000) tripMoveMs += now - tripLastMs;
    }
    if (kmh > tripMaxKmh && kmh < 400) tripMaxKmh = kmh;
  }
  tripLat = la; tripLon = lo; tripHave = true; tripLastMs = now;
}

// ---- punto di ritorno (salvato in memoria) ----
Preferences wptPrefs;
bool   wptOk = false;
double wptLat = 0, wptLon = 0;
void wptLoad(){
  wptPrefs.begin("gps", true);
  wptOk = wptPrefs.getBool("ok", false); wptLat = wptPrefs.getDouble("lat", 0); wptLon = wptPrefs.getDouble("lon", 0);
  wptPrefs.end();
}
void wptSet(bool ok, double la, double lo){
  wptPrefs.begin("gps", false);
  wptPrefs.putBool("ok", ok); wptPrefs.putDouble("lat", la); wptPrefs.putDouble("lon", lo);
  wptPrefs.end();
  wptOk = ok; wptLat = la; wptLon = lo;
}

void gpsInit(){
  if (gpsReady) return;
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  gpsReady = true;
}
void handleGpsRx(){
  if (!gpsReady) return;
  while (gpsSerial.available()){
    char c = gpsSerial.read();
    nmeaFeed(c);
    if (gps.encode(c) && gps.location.isUpdated()) tripUpdate();
    gpsLastChar = millis(); gpsCharCount++;
  }
}
bool gpsModuleConnected(){ return gpsReady && gpsCharCount>0 && (millis()-gpsLastChar < 3000); }
int  gpsFixType(){   // 1=nessun fix, 2=2D, 3=3D (0 = sconosciuto/non ancora ricevuto)
  if (gsaFixN.isValid()) return atoi(gsaFixN.value());
  if (gsaFixP.isValid()) return atoi(gsaFixP.value());
  return gps.location.isValid() ? 2 : 0;   // stima grezza se la frase GSA non e' ancora arrivata
}
float gpsPdop(){ if (gsaPdopN.isValid()) return atof(gsaPdopN.value()); if (gsaPdopP.isValid()) return atof(gsaPdopP.value()); return -1; }
float gpsVdop(){ if (gsaVdopN.isValid()) return atof(gsaVdopN.value()); if (gsaVdopP.isValid()) return atof(gsaVdopP.value()); return -1; }

// sincronizza l'orologio dal GPS (utile senza WiFi/internet: l'unica alternativa
// finora era l'NTP). Il GPS da' l'ora in UTC -> per calcolare l'epoch corretto
// scambio temporaneamente il fuso a UTC puro, converto, e ripristino TZ_INFO
// (altrimenti mktime() interpreterebbe l'orario UTC come se fosse gia' locale).
const char* gpsSyncState = "";
bool gpsTimeSync(){
  if (!(gps.date.isValid() && gps.time.isValid())) { gpsSyncState = "nessun dato GPS valido"; return false; }
  if (gps.date.age() > 2000 || gps.time.age() > 2000) { gpsSyncState = "dato GPS non aggiornato"; return false; }
  struct tm utcTm = {};
  utcTm.tm_year = gps.date.year() - 1900;
  utcTm.tm_mon  = gps.date.month() - 1;
  utcTm.tm_mday = gps.date.day();
  utcTm.tm_hour = gps.time.hour();
  utcTm.tm_min  = gps.time.minute();
  utcTm.tm_sec  = gps.time.second();
  utcTm.tm_isdst = 0;
  setenv("TZ", "UTC0", 1); tzset();
  time_t utcEpoch = mktime(&utcTm);
  setenv("TZ", TZ_INFO, 1); tzset();
  if (utcEpoch <= 0) { gpsSyncState = "errore conversione"; return false; }
  struct timeval tv; tv.tv_sec = utcEpoch; tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
  gpsSyncState = "ora sincronizzata!";
  return true;
}

// ---- METEO (OpenWeatherMap, richiede WIFI + un fix GPS) ----
// Uso la posizione del GPS (pagina GPS) per chiedere a OpenWeatherMap sia il
// meteo attuale sia le previsioni delle prossime ore (endpoint "forecast",
// step di 3h) via HTTPS. "setInsecure()" salta la verifica del certificato del
// server: evita di dover incorporare il certificato radice nel firmware,
// compromesso accettabile per un servizio meteo hobbistico (non e' un dato
// sensibile). L'aggiornamento e' manuale (KEY2): connessione WiFi + le due
// richieste impiegano qualche secondo, non ha senso rifarle di continuo.
enum { WX_CLEAR, WX_CLOUDS, WX_RAIN, WX_STORM, WX_SNOW, WX_FOG, WX_OTHER };
bool   wxBusy     = false;
String wxState    = "KEY2 = aggiorna";
bool   wxHaveData = false;
int    wxCat = WX_OTHER;
float  wxTemp=0, wxFeels=0, wxHum=0, wxPress=0, wxWindSpd=0;
String wxDesc = "";
uint32_t wxUpdated = 0;   // millis() dell'ultimo aggiornamento riuscito
int    wxView = 0;        // 0 = ATTUALE (con icona animata), 1 = PROSSIME ORE
const int WX_FC_N = 5;
uint32_t wxFcTime[WX_FC_N];
float    wxFcTemp[WX_FC_N];
int      wxFcCat[WX_FC_N];
int      wxFcCount = 0;

int wxCatFromMain(const String& m){
  if (m=="Clear") return WX_CLEAR;
  if (m=="Clouds") return WX_CLOUDS;
  if (m=="Rain" || m=="Drizzle") return WX_RAIN;
  if (m=="Thunderstorm") return WX_STORM;
  if (m=="Snow") return WX_SNOW;
  if (m=="Mist"||m=="Fog"||m=="Haze"||m=="Smoke"||m=="Dust"||m=="Sand") return WX_FOG;
  return WX_OTHER;
}
// icona meteo animata: nessuna immagine, solo primitive disegnate a mano e
// animate con millis(), cosi' funziona anche a schermo piccolo senza sprite esterni.
void drawWxIcon(int cx, int cy, int r, int cat, uint32_t t){
  float ph = (t % 3000) / 3000.0f;   // fase 0..1 ogni 3s, ciclica
  switch (cat){
    case WX_CLEAR: {
      canvas.fillCircle(cx, cy, (int)(r*0.55f), TFT_YELLOW);
      for (int i=0;i<8;i++){
        float a = ph*6.283f + i*0.785f;
        int x0=cx+(int)(cosf(a)*r*0.7f),  y0=cy+(int)(sinf(a)*r*0.7f);
        int x1=cx+(int)(cosf(a)*r*1.05f), y1=cy+(int)(sinf(a)*r*1.05f);
        canvas.drawLine(x0,y0,x1,y1,TFT_YELLOW);
      }
      break;
    }
    case WX_CLOUDS: {
      int dx = (int)(sinf(ph*6.283f)*4);
      canvas.fillCircle(cx-(int)(r*0.3f)+dx, cy,            (int)(r*0.45f), TFT_WHITE);
      canvas.fillCircle(cx+(int)(r*0.25f)+dx, cy-(int)(r*0.15f), (int)(r*0.5f),  TFT_WHITE);
      canvas.fillCircle(cx+(int)(r*0.05f)+dx, cy+(int)(r*0.15f), (int)(r*0.4f),  0xC618);
      break;
    }
    case WX_RAIN: {
      canvas.fillCircle(cx-(int)(r*0.2f), cy-(int)(r*0.2f), (int)(r*0.45f), TFT_WHITE);
      canvas.fillCircle(cx+(int)(r*0.25f), cy-(int)(r*0.1f), (int)(r*0.4f), 0xC618);
      for (int i=0;i<4;i++){
        float off = fmodf(ph*2.0f + i*0.25f, 1.0f);
        int xx = cx - (int)(r*0.6f) + i*(int)(r*0.4f);
        int y0 = cy + (int)(r*0.3f) + (int)(off*r*0.7f);
        canvas.drawLine(xx, y0, xx-2, y0+6, TFT_CYAN);
      }
      break;
    }
    case WX_STORM: {
      canvas.fillCircle(cx, cy-(int)(r*0.15f), (int)(r*0.5f), 0x8410);
      if (fmodf(ph*4.0f,1.0f) < 0.15f)
        canvas.fillTriangle(cx-4, cy, cx+6, cy, cx-2, cy+(int)(r*0.7f), TFT_YELLOW);
      break;
    }
    case WX_SNOW: {
      canvas.fillCircle(cx-(int)(r*0.2f), cy-(int)(r*0.2f), (int)(r*0.4f), 0xC618);
      for (int i=0;i<5;i++){
        float off = fmodf(ph + i*0.2f, 1.0f);
        int xx = cx - (int)(r*0.7f) + i*(int)(r*0.35f);
        int yy = cy - (int)(r*0.3f) + (int)(off*r*1.3f);
        canvas.drawLine(xx-2,yy,xx+2,yy,TFT_WHITE);
        canvas.drawLine(xx,yy-2,xx,yy+2,TFT_WHITE);
      }
      break;
    }
    case WX_FOG: {
      for (int i=0;i<3;i++){
        int yy = cy - (int)(r*0.3f) + i*(int)(r*0.3f);
        int off = (int)(sinf(ph*6.283f+i)*4);
        canvas.drawLine(cx-(int)(r*0.7f)+off, yy, cx+(int)(r*0.7f)+off, yy, COL_MUTED);
      }
      break;
    }
    default: canvas.drawCircle(cx, cy, (int)(r*0.5f), TFT_WHITE); break;
  }
}

bool weatherFetch(){
  double lat, lon;
  if (gps.location.isValid()){ lat = gps.location.lat(); lon = gps.location.lng(); }
  else if (gLocValid){ lat = gLocLat; lon = gLocLon; }   // posizione mandata dall'app
  else { wxState = "serve GPS o app"; return false; }
  if (gOwmKey.length() == 0){ wxState = "manca chiave OWM"; return false; }

  wxBusy = true; wxState = "connessione WiFi..."; render();
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF); delay(150);
  WiFi.mode(WIFI_STA); delay(150);
  WiFi.begin(gWifiSsid.c_str(), gWifiPass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status()!=WL_CONNECTED && millis()-t0<15000) delay(200);
  if (WiFi.status()!=WL_CONNECTED){
    wxState = "WiFi fallito"; WiFi.mode(WIFI_OFF); wxBusy=false; return false;
  }

  bool ok = false;
  WiFiClientSecure client;
  client.setInsecure();

  // --- meteo attuale ---
  wxState = "richiesta meteo..."; render();
  {
    HTTPClient http;
    char url[220];
    snprintf(url, sizeof(url),
      "https://api.openweathermap.org/data/2.5/weather?lat=%.6f&lon=%.6f&appid=%s&units=metric&lang=it",
      lat, lon, gOwmKey.c_str());
    if (http.begin(client, url)){
      int code = http.GET();
      if (code == 200){
        String payload = http.getString();
        JsonDocument doc;
        if (!deserializeJson(doc, payload)){
          wxTemp    = doc["main"]["temp"]       | 0.0;
          wxFeels   = doc["main"]["feels_like"] | 0.0;
          wxHum     = doc["main"]["humidity"]   | 0.0;
          wxPress   = doc["main"]["pressure"]   | 0.0;
          wxWindSpd = (doc["wind"]["speed"] | 0.0) * 3.6f;   // m/s -> km/h
          wxDesc    = String((const char*)(doc["weather"][0]["description"] | ""));
          wxCat     = wxCatFromMain(String((const char*)(doc["weather"][0]["main"] | "")));
          wxHaveData = true; wxUpdated = millis();
          ok = true;
        }
      }
      http.end();
    }
  }

  // --- previsioni prossime ore (step 3h, "cnt" limita la risposta lato server) ---
  if (ok){
    wxState = "previsioni..."; render();
    HTTPClient http2;
    char url2[220];
    snprintf(url2, sizeof(url2),
      "https://api.openweathermap.org/data/2.5/forecast?lat=%.6f&lon=%.6f&appid=%s&units=metric&lang=it&cnt=%d",
      lat, lon, gOwmKey.c_str(), WX_FC_N);
    if (http2.begin(client, url2)){
      int code2 = http2.GET();
      if (code2 == 200){
        String payload2 = http2.getString();
        JsonDocument doc2;
        if (!deserializeJson(doc2, payload2)){
          JsonArray list = doc2["list"].as<JsonArray>();
          wxFcCount = 0;
          for (JsonObject e : list){
            if (wxFcCount >= WX_FC_N) break;
            wxFcTime[wxFcCount] = e["dt"] | 0;
            wxFcTemp[wxFcCount] = e["main"]["temp"] | 0.0;
            wxFcCat[wxFcCount]  = wxCatFromMain(String((const char*)(e["weather"][0]["main"] | "")));
            wxFcCount++;
          }
        }
      }
      http2.end();
    }
  }

  wxState = ok ? "aggiornato!" : "errore richiesta";
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  wxBusy = false;
  return ok;
}

// ---- BLE (stack condiviso: air-mouse HID + configurazione WiFi) ----
// Un solo radio BLE, un solo NimBLEDevice::init()/server: sia il mouse HID sia
// il servizio di configurazione WiFi (piu' sotto) vivono sullo stesso server,
// aggiunti come servizi separati la prima volta che la relativa pagina/modalita'
// viene usata. Il nome del dispositivo e' generico ("Nesso N1") perche' ora
// serve entrambi gli scopi.
bool bleConnected  = false;   // true se un centrale (PC/telefono) e' connesso via BLE
bool bleStackReady = false;
NimBLEServer* gBleServer = nullptr;
// dichiarati qui (non piu' giu' nella sezione AIR MOUSE) perche' servono anche
// a bleAdvertiseStart(), definita prima di quella sezione nel file.
NimBLEServer*         mBleServer   = nullptr;
NimBLEHIDDevice*      mHid         = nullptr;
NimBLECharacteristic* mInputMouse  = nullptr;
bool mouseInited = false;
class SharedBleServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
    bleConnected = true;
    // di default l'intervallo di connessione negoziato puo' essere lento
    // (anche 30-50 ms) -> per il mouse i movimenti arriverebbero "a raffica"
    // invece che fluidi. Chiedo un intervallo corto (7.5-15 ms) per chiunque si connetta.
    s->updateConnParams(info.getConnHandle(), 6, 12, 0, 400);
    // Piu' centrali insieme (PC come mouse/tastiera + telefono con l'app): dopo una
    // connessione NimBLE smette di pubblicizzarsi, quindi riparto se c'e' ancora posto,
    // altrimenti col PC collegato il telefono non vedrebbe mai il Nesso.
    if (s->getConnectedCount() < CONFIG_BT_NIMBLE_MAX_CONNECTIONS) NimBLEDevice::startAdvertising();
  }
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& info, int reason) override {
    // qui la connessione chiusa e' gia' tolta dal conteggio (NimBLEServer.cpp)
    bleConnected = s->getConnectedCount() > 0; NimBLEDevice::startAdvertising();
  }
};
void bleStackInit(){
  if (bleStackReady) return;
  NimBLEDevice::init("Nesso N1");
  gBleServer = NimBLEDevice::createServer();
  gBleServer->setCallbacks(new SharedBleServerCB());
  bleStackReady = true;
}

// ---- CONFIGURAZIONE WIFI VIA BLE ----
// Da telefono, con una app BLE generica (nRF Connect su Android, LightBlue su
// iOS): connettiti al dispositivo "Nesso N1", apri il servizio di config WiFi,
// scrivi il nome della rete nella caratteristica SSID (testo semplice) e la
// password in quella PASSWORD. Scrivere la PASSWORD e' anche il "conferma e
// salva": da quel momento il Nesso N1 usa quella rete (salvata in memoria non
// volatile, sopravvive al riavvio) al posto di quella scritta nel codice.
#define WIFICFG_SVC_UUID  "6f6a1000-b5a3-4393-a0a9-e50e24dcca9e"
#define WIFICFG_SSID_UUID "6f6a1001-b5a3-4393-a0a9-e50e24dcca9e"
#define WIFICFG_PASS_UUID "6f6a1002-b5a3-4393-a0a9-e50e24dcca9e"
#define WIFICFG_STAT_UUID "6f6a1003-b5a3-4393-a0a9-e50e24dcca9e"
NimBLECharacteristic* wcfgSsidChr = nullptr;
NimBLECharacteristic* wcfgPassChr = nullptr;
NimBLECharacteristic* wcfgStatChr = nullptr;
bool   wcfgReady = false;
String wcfgPendingSsid = "";
class WifiCfgCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    std::string v = c->getValue();
    if (c == wcfgSsidChr){
      wcfgPendingSsid = String(v.c_str());
    } else if (c == wcfgPassChr){
      String pass = String(v.c_str());
      if (wcfgPendingSsid.length() > 0){
        wifiCredsSave(wcfgPendingSsid, pass);
        std::string msg = std::string("salvato: ") + wcfgPendingSsid.c_str();
        wcfgStatChr->setValue(msg);
        wcfgStatChr->notify();
      }
    }
  }
};
void wifiCfgInit(){
  if (wcfgReady) return;
  bleStackInit();
  NimBLEService* svc = gBleServer->createService(WIFICFG_SVC_UUID);
  wcfgSsidChr = svc->createCharacteristic(WIFICFG_SSID_UUID, NIMBLE_PROPERTY::WRITE);
  wcfgPassChr = svc->createCharacteristic(WIFICFG_PASS_UUID, NIMBLE_PROPERTY::WRITE);
  wcfgStatChr = svc->createCharacteristic(WIFICFG_STAT_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  static WifiCfgCB cb;
  wcfgSsidChr->setCallbacks(&cb);
  wcfgPassChr->setCallbacks(&cb);
  wcfgStatChr->setValue(std::string("in attesa"));
  // NB: niente svc->start()/server->start() qui, ne' l'UUID di questo servizio
  // nell'advertising: vedi bleAdvertiseStart() per il perche'.
  wcfgReady = true;
}
void bleAdvertiseStart(){
  // Configurazione di sicurezza + avvio del server/advertising fatti UNA SOLA
  // VOLTA, qui, dopo che tutti i servizi GATT (HID mouse + config WiFi) sono
  // gia' stati creati da mouseInit()/wifiCfgInit(). Il profilo HID-over-GATT
  // richiede il bonding: Windows lo accetta anche senza, ma Android in pratica
  // ignora/nasconde i dispositivi HID BLE che non lo supportano. "Just Works"
  // (nessun PIN da digitare, bonding si' / MITM e secure-connections no) e' la
  // configurazione minima compatibile con entrambi.
  NimBLEDevice::setSecurityAuth(true, false, false);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setAppearance(HID_MOUSE);
  if (mHid) adv->addServiceUUID(mHid->getHidService()->getUUID());
  // niente UUID del servizio wifi-cfg in advertising: il pacchetto BLE
  // "legacy" ha un limite di 31 byte, gia' quasi pieno con nome + UUID HID, e
  // un secondo UUID a 128 bit rischia di farlo sforare (alcuni scanner, Android
  // in primis, ignorano pacchetti malformati). Non serve comunque: una volta
  // connesso, qualunque app BLE scopre tutti i servizi via GATT discovery.
  adv->enableScanResponse(true);
  // NimBLEDevice::init(nome) imposta il nome SOLO nella caratteristica GAP
  // (leggibile dopo la connessione) -> senza questa riga il pacchetto di
  // advertising/scan-response non contiene il nome, ed e' esattamente per
  // questo che appariva "senza nome" negli scanner (nRF Connect, Android).
  adv->setName("Nesso N1");
  gBleServer->start();
  adv->start();
}

// ---- AIR MOUSE (BLE HID, implementato su NimBLE-Arduino) ----
// Il Nesso N1 si presenta a Windows come un mouse Bluetooth LE (HID over GATT).
// Da Windows: Impostazioni > Bluetooth e dispositivi > Aggiungi dispositivo,
// scegli "Nesso N1" (nome del dispositivo BLE, condiviso anche dalla config
// WiFi). Il cursore segue la VELOCITA' di rotazione del
// polso (giroscopio, come i telecomandi "air mouse" veri), non l'inclinazione
// assoluta: niente drift, e non serve tenerlo in una posa precisa. La versione
// con l'accelerometro (tilt assoluta) era instabile perche' il rumore del
// sensore finiva direttamente sul cursore ad ogni giro di loop() senza filtro
// ne' limite di frequenza -> ora c'e' un filtro passa-basso sul giroscopio,
// una zona morta, una calibrazione del bias a riposo e un invio a ~80 Hz fisso.
// Report HID standard a 4 byte: [bottoni, X relativo, Y relativo, rotellina].
static const uint8_t MOUSE_REPORT_MAP[] = {
  0x05,0x01, 0x09,0x02, 0xA1,0x01, 0x85,0x01,
  0x09,0x01, 0xA1,0x00,
    0x05,0x09, 0x19,0x01, 0x29,0x03,
    0x15,0x00, 0x25,0x01, 0x95,0x03, 0x75,0x01, 0x81,0x02,
    0x95,0x01, 0x75,0x05, 0x81,0x03,
    0x05,0x01,
    0x09,0x30, 0x09,0x31, 0x09,0x38,
    0x15,0x81, 0x25,0x7F, 0x75,0x08, 0x95,0x03, 0x81,0x06,
  0xC0,
  0xC0,
  // tastiera (report 2): usata dalla pagina COMPANION per installare l'app sul PC
  // [modificatori, riservato, 6 tasti] + report di uscita coi LED (serve Bloc Num)
  0x05,0x01, 0x09,0x06, 0xA1,0x01, 0x85,0x02,
    0x05,0x07, 0x19,0xE0, 0x29,0xE7, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02,
    0x95,0x01, 0x75,0x08, 0x81,0x01,
    0x05,0x08, 0x19,0x01, 0x29,0x05, 0x95,0x05, 0x75,0x01, 0x91,0x02,
    0x95,0x01, 0x75,0x03, 0x91,0x01,
    0x05,0x07, 0x19,0x00, 0x29,0x65, 0x15,0x00, 0x25,0x65, 0x95,0x06, 0x75,0x08, 0x81,0x00,
  0xC0
};
NimBLECharacteristic* mInputKb  = nullptr;   // tasti premuti (report 2)
NimBLECharacteristic* mOutputKb = nullptr;   // LED dal PC (Bloc Num, Maiusc...)
volatile uint8_t kbLeds = 0; volatile bool kbLedKnown = false;
class KbLedCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    std::string v = c->getValue();
    if(!v.empty()){ kbLeds = (uint8_t)v[0]; kbLedKnown = true; }
  }
};
bool  mouseHold      = false;      // tocco = blocca il puntatore (per riposizionare il polso)
// VERO JOYSTICK: posizione = direzione + velocita', torna sempre al centro da
// solo quando rilasci (nessuna integrazione -> nessuna deriva possibile, e'
// un valore ASSOLUTO ricalcolato ad ogni campione). La versione con la BOLLA si
// rompeva perche' l'angolo veniva letto con atan2 su assi FISSI dello schermo,
// che vanno in singolarita' se il dispositivo e' impugnato come un puntatore
// (un asse si avvicina a zero). Qui invece il tilt e' la PROIEZIONE del vettore
// di gravita' corrente su un piano perpendicolare al riferimento calibrato (la
// posa con cui tieni il dispositivo quando entri in pagina/sblocchi) -> nessuna
// singolarita' in nessuna posa, e nessuna deriva perche' non si integra nulla.
float mRefX=0, mRefY=0, mRefZ=1;     // vettore di gravita' calibrato (posa "centro")
float mTanXx=1, mTanXy=0, mTanXz=0;  // base tangente "X schermo" (perpendicolare al riferimento)
float mTanYx=0, mTanYy=1, mTanYz=0;  // base tangente "Y schermo"
float sAX=0, sAY=0;                  // proiezione filtrata (g), usata anche per il pallino in UI
float mAccX = 0, mAccY = 0;          // resto frazionario per movimento fluido anche a bassa velocita'
uint32_t mLastUpdate = 0;
const float ACC_FILTER    = 0.35f;   // filtro passa-basso leggero (solo rumore: essendo assoluto non serve stabilizzare la deriva)
const float MOUSE_DEAD    = 0.025f;  // g, zona morta al centro
const float MOUSE_MAXTILT = 0.22f;   // g, tilt per la velocita' massima: basta poca inclinazione
const float MOUSE_SENS    = 500.0f;  // px/s alla massima inclinazione
const uint32_t MOUSE_UPDATE_MS = 12; // ~80 Hz, come un mouse USB tipico

void mouseInit(){
  if (mouseInited) return;
  bleStackInit();
  mBleServer = gBleServer;

  mHid = new NimBLEHIDDevice(mBleServer);
  mHid->setManufacturer("M5Stack");
  mHid->setPnp(0x02, 0xE502, 0xA111, 0x0100);
  mHid->setHidInfo(0x00, 0x01);
  mHid->setReportMap((uint8_t*)MOUSE_REPORT_MAP, sizeof(MOUSE_REPORT_MAP));
  mInputMouse = mHid->getInputReport(1);
  mInputKb    = mHid->getInputReport(2);
  mOutputKb   = mHid->getOutputReport(2);
  static KbLedCB kbLedCb;
  mOutputKb->setCallbacks(&kbLedCb);
  mHid->setBatteryLevel(100);
  // NB: niente setSecurityAuth/advertising/server->start() qui: li faccio una
  // volta sola, in bleAdvertiseStart(), DOPO che tutti i servizi (HID + wifi-
  // cfg) sono stati creati. La libreria stessa lo richiede (vedi il commento
  // "no-op now, services started by server start" in NimBLEHIDDevice::startServices):
  // avviare il server/advertising piu' volte con servizi aggiunti in mezzo, come
  // facevo prima, puo' produrre un pacchetto BLE instabile che alcuni scanner
  // (Android, nRF Connect) scartano anche se Windows lo tollera.
  mouseInited = true;
}
void mouseCalibrate(){
  // media di alcuni campioni da fermo per prendere il vettore di gravita' della
  // posa attuale come "centro" del joystick.
  float sx=0, sy=0, sz=0; const int N=20;
  for(int i=0;i<N;i++){
    float ax=0,ay=0,az=0; M5.Imu.update(); M5.Imu.getAccelData(&ax,&ay,&az);
    sx += ax; sy += ay; sz += az; delay(4);
  }
  float rx=sx/N, ry=sy/N, rz=sz/N;
  float mag = sqrtf(rx*rx+ry*ry+rz*rz); if (mag < 0.1f) mag = 1.0f;
  mRefX = rx/mag; mRefY = ry/mag; mRefZ = rz/mag;

  // costruisco una base tangente ("X schermo"/"Y schermo") perpendicolare al
  // riferimento: qualunque sia la posa, questa base non degenera mai (a meno
  // di non tenere il dispositivo esattamente verticale, gestito col fallback).
  float upx=0, upy=0, upz=1;
  if (fabsf(mRefZ) > 0.9f) { upx=0; upy=1; upz=0; }
  float tx = mRefY*upz - mRefZ*upy;
  float ty = mRefZ*upx - mRefX*upz;
  float tz = mRefX*upy - mRefY*upx;
  float tl = sqrtf(tx*tx+ty*ty+tz*tz); if (tl < 1e-4f) tl = 1.0f;
  mTanXx = tx/tl; mTanXy = ty/tl; mTanXz = tz/tl;
  mTanYx = mRefY*mTanXz - mRefZ*mTanXy;
  mTanYy = mRefZ*mTanXx - mRefX*mTanXz;
  mTanYz = mRefX*mTanXy - mRefY*mTanXx;

  sAX = sAY = mAccX = mAccY = 0;
  mLastUpdate = millis();
}
void mouseSend(uint8_t btn, int8_t dx, int8_t dy, int8_t wheel){
  uint8_t rpt[4] = { btn, (uint8_t)dx, (uint8_t)dy, (uint8_t)wheel };
  mInputMouse->setValue(rpt, sizeof(rpt));
  mInputMouse->notify();
}
void mouseUpdate(){
  if (!mouseInited || !bleConnected || mouseHold) return;
  uint32_t now = millis();
  if (now - mLastUpdate < MOUSE_UPDATE_MS) return;   // invio a frequenza fissa, non ad ogni loop()
  float dt = (now - mLastUpdate) / 1000.0f;
  if (dt > 0.1f) dt = MOUSE_UPDATE_MS / 1000.0f;      // dopo una pausa lunga non fare uno scatto
  mLastUpdate = now;

  M5.Imu.update();
  float ax=0,ay=0,az=0; M5.Imu.getAccelData(&ax,&ay,&az);

  // proiezione del vettore di gravita' corrente sul piano tangente calibrato:
  // e' un valore ASSOLUTO (non integrato) -> torna sempre a zero da solo quando
  // il polso torna alla posa di calibrazione, come una levetta con la molla.
  float px = ax*mTanXx + ay*mTanXy + az*mTanXz;
  float py = ax*mTanYx + ay*mTanYy + az*mTanYz;
  sAX = sAX*(1.0f-ACC_FILTER) + px*ACC_FILTER;
  sAY = sAY*(1.0f-ACC_FILTER) + py*ACC_FILTER;

  float dist = sqrtf(sAX*sAX + sAY*sAY);
  if (dist >= MOUSE_DEAD){
    // direzione dalla proiezione, velocita' dalla distanza dal centro (curva
    // quadratica: fine vicino al centro, veloce vicino al bordo)
    float norm  = constrain((dist-MOUSE_DEAD) / (MOUSE_MAXTILT-MOUSE_DEAD), 0.0f, 1.0f);
    float speed = norm*norm * MOUSE_SENS;
    float ux = sAX/dist, uy = sAY/dist;
    mAccX +=  ux*speed*dt;
    mAccY += -uy*speed*dt;
  }
  int mx = (int)mAccX, my = (int)mAccY;
  mAccX -= mx; mAccY -= my;
  mx = constrain(mx, -100, 100); my = constrain(my, -100, 100);
  if (mx != 0 || my != 0) mouseSend(0, mx, my, 0);
}
void mouseClick(){
  if (!mouseInited || !bleConnected) return;
  mouseSend(1, 0, 0, 0); delay(30); mouseSend(0, 0, 0, 0);   // click sinistro: premi + rilascia
}

// ---- TEMPO ----
void shiftTime(long secs){ time_t t=time(nullptr)+secs; struct timeval tv; tv.tv_sec=t; tv.tv_usec=0; settimeofday(&tv,nullptr); }
String clockStr(){ struct tm ti; if(!getLocalTime(&ti,5)) return "--:--"; char b[8]; strftime(b,8,"%H:%M",&ti); return String(b); }
String clockStrSec(){ struct tm ti; if(!getLocalTime(&ti,5)) return "--:--:--"; char b[12]; strftime(b,12,"%H:%M:%S",&ti); return String(b); }
const char* ntpState = "premi NTP";
bool ntpSync(){
  ntpState = "connessione..."; renderBarOnly();
  // reset pulito della radio: dopo un WIFI_OFF (scan/sync precedente) il solo
  // WIFI_STA a volte non aggancia su ESP32-C6. Ciclo OFF->STA con piccole pause.
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF); delay(150);
  WiFi.mode(WIFI_STA); delay(150);
  WiFi.begin(gWifiSsid.c_str(), gWifiPass.c_str());
  uint32_t t0=millis(); while(WiFi.status()!=WL_CONNECTED && millis()-t0<15000) delay(200);
  if(WiFi.status()!=WL_CONNECTED){
    Serial.printf("[WiFi] connect fallito, status=%d\n", WiFi.status());
    ntpState="WiFi fallito"; WiFi.mode(WIFI_OFF); return false;
  }
  Serial.printf("[WiFi] connesso: %s\n", WiFi.localIP().toString().c_str());
  ntpState = "sync NTP..."; renderBarOnly();
  // l'orologio e' gia' preimpostato (2024), quindi getLocalTime tornerebbe "valido"
  // all'istante: azzero l'ora cosi' attende il vero aggiornamento NTP prima che io
  // spenga il WiFi. Se va in timeout, ripristino l'ora precedente.
  time_t before = time(nullptr); uint32_t ms0 = millis();
  struct timeval z; z.tv_sec=0; z.tv_usec=0; settimeofday(&z, nullptr);
  configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
  struct tm ti; bool ok = getLocalTime(&ti, 8000);   // attende l'ora reale dalla rete
  if(!ok){ struct timeval r; r.tv_sec=before+(millis()-ms0)/1000; r.tv_usec=0; settimeofday(&r,nullptr); }
  ntpState = ok ? "ora aggiornata!" : "NTP timeout";
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);   // spengo la radio dopo la sync
  return ok;
}

// ---- stato UI: feedback SYNC, risparmio, torcia, cronometro ----
bool ntpBusy = false;                  // SYNC in corso -> pulsante evidenziato
int  setupMode = 0;                    // 0 = ora, 1 = batteria, 2 = risparmio, 3 = wifi
const int NUM_SETUP = 4;
// risparmio: solo timeout schermo. NB: il backlight del Nesso N1 e' on/off
// (pin IO-expander E1.P2, niente PWM) quindi NON e' dimmerabile via software.
const uint32_t SCR_TIMEOUTS[] = {0, 15000, 30000, 60000, 120000, 300000};
const char*    SCR_TLABEL[]   = {"Off", "15 s", "30 s", "1 m", "2 m", "5 m"};
const int NUM_SCR = 6; int scrIdx = 3;          // default: schermo off dopo 1 min
bool screenOn = true; uint32_t lastActivity = 0;
// torcia: il backlight non si dima, quindi l'intensita' e' resa con la tonalita'
// del riempimento (piu' chiaro = passa piu' luce attraverso l'LCD).
const uint16_t TORCH_SHADE[] = {0x4208, 0x8410, 0xC618, 0xFFFF};
const char*    TORCH_LBL[]   = {"25%", "50%", "75%", "MAX"};
const int TORCH_N = 4; int torchLevel = 3;
bool cronoRun = false; uint32_t cronoStart = 0, cronoAcc = 0;
// gioco biglia (inclinazione tramite BMI270)
float ballX=0, ballY=0, ballVX=0, ballVY=0;
int   tgtX=0, tgtY=0, gScore=0; bool gInit=false;
void ntpSyncUI(){ ntpBusy=true; render(); ntpSync(); ntpBusy=false; }

// ================= GRAFICA =====================================
void drawBatt(int x,int y,int w,int h){
  canvas.drawRoundRect(x,y,w,h,2,TFT_WHITE);
  canvas.fillRect(x+w,y+h/3,2,h/3,TFT_WHITE);
  uint16_t c = gLevel>50?TFT_GREEN:(gLevel>20?TFT_ORANGE:TFT_RED);
  if(gLevel>=0){ int f=constrain(gLevel,0,100)*(w-3)/100; canvas.fillRect(x+2,y+2,f,h-4,c); }
  if(gChg){ canvas.drawLine(x+w/2,y+2,x+w/2-3,y+h/2,TFT_YELLOW); canvas.drawLine(x+w/2-3,y+h/2,x+w/2+3,y+h/2,TFT_YELLOW); canvas.drawLine(x+w/2+3,y+h/2,x+w/2,y+h-2,TFT_YELLOW); }
}
void statusBar(){
  canvas.fillRect(0,0,W,BAR_H,COL_BAR);
  canvas.setTextFont(&fonts::Font0);
  // ora a sinistra
  canvas.setTextColor(TFT_WHITE,COL_BAR);
  canvas.setTextDatum(middle_left);
  canvas.drawString(clockStr().c_str(), 4, BAR_H/2-1);
  // titolo della pagina, centrato
  canvas.setTextColor(COL_ACCENT,COL_BAR);
  canvas.setTextDatum(middle_center);
  canvas.drawString(TITLE[page], W/2, BAR_H/2-1);
  // batteria a destra: solo icona (la % esatta e' nella pagina SETUP)
  drawBatt(W-26,5,20,12);
  // indicatore di pagina: barra segmentata sul bordo basso della status bar
  int segW = W/PG_COUNT;
  for(int i=0;i<PG_COUNT;i++)
    canvas.fillRect(i*segW+1, BAR_H-2, segW-2, 2, (i==page)?COL_ACCENT:COL_LINE);
  canvas.setTextDatum(top_left);
}
// barre di segnale (4 tacche) in base a rssi
void signalBars(int x,int y,int rssi){
  int n = rssi>-55?4:(rssi>-67?3:(rssi>-78?2:1));
  uint16_t c = n>=3?TFT_GREEN:(n==2?TFT_ORANGE:TFT_RED);
  for(int i=0;i<4;i++){ int bh=4+i*3; canvas.drawRect(x+i*5,y+12-bh,3,bh,TFT_DARKGREY); if(i<n) canvas.fillRect(x+i*5,y+12-bh,3,bh,c); }
}
void drawBtnC(const TBtn& b, uint16_t col){
  canvas.fillRoundRect(b.x,b.y,b.w,b.h,5,col);
  canvas.drawRoundRect(b.x,b.y,b.w,b.h,5,TFT_WHITE);
  canvas.setTextColor(TFT_WHITE,col); canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font0); canvas.drawString(b.lbl,b.x+b.w/2,b.y+b.h/2);
  canvas.setTextDatum(top_left);
}
void drawBtn(const TBtn& b){ drawBtnC(b, b.col); }
void drawSeg(int x0,int y0,int x1,int y1,uint16_t c,int r){
  int dx=x1-x0,dy=y1-y0,s=max(abs(dx),abs(dy)); if(s<1)s=1;
  for(int i=0;i<=s;i++) canvas.fillCircle(x0+dx*i/s,y0+dy*i/s,r,c);
}

// ----- pulsanti delle pagine -----
// IR: il cerchio "power" e' disegnato a mano al centro
const int IR_CX = W/2, IR_CY = BAR_H+70, IR_CR = 40;
// SETUP pagina 1 (orologio)
TBtn setHm = {8,  86, 26, 26, "H-", TFT_NAVY};
TBtn setHp = {38, 86, 26, 26, "H+", TFT_NAVY};
TBtn setMm = {72, 86, 26, 26, "M-", TFT_NAVY};
TBtn setMp = {102,86, 26, 26, "M+", TFT_NAVY};
TBtn setNtp= {18, 120, 100, 26, "SYNC NTP", TFT_DARKGREEN};
// SETUP pagina 3 (risparmio): selettore timeout schermo
TBtn scrMinus = {8,    96, 34, 30, "-", TFT_NAVY};
TBtn scrPlus  = {W-42, 96, 34, 30, "+", TFT_NAVY};

// ----- render per pagina -----
void renderDraw(){   // canvas e' persistente: ridisegno solo barra + tavolozza
  statusBar();
  int sw = W/NPEN;
  for(int i=0;i<NPEN;i++){
    canvas.fillRect(i*sw, H-PAL_H, sw, PAL_H, penCols[i]);
    if(penCols[i]==TFT_BLACK){ canvas.drawLine(i*sw+4,H-PAL_H+4,i*sw+sw-4,H-4,TFT_WHITE); } // gomma
    if(i==penIdx) canvas.drawRect(i*sw,H-PAL_H,sw,PAL_H,TFT_YELLOW);
    else          canvas.drawRect(i*sw,H-PAL_H,sw,PAL_H,0x4208);
  }
  canvas.pushSprite(0,0);
}
void renderLevel(){
  canvas.fillSprite(COL_BG); statusBar();
  float ax=0,ay=0,az=0; M5.Imu.update(); M5.Imu.getAccelData(&ax,&ay,&az);
  // smoothing (media esponenziale) per ridurre il tremolio
  sAx = sAx*0.82f + ax*0.18f; sAy = sAy*0.82f + ay*0.18f; sAz = sAz*0.82f + az*0.18f;
  ax = sAx; ay = sAy; az = sAz;

  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  canvas.setTextColor(TFT_CYAN,COL_BG);
  canvas.drawString(levelMode==0 ? "LIVELLA  (KEY2)" : "INCLINOMETRO (KEY2)", W/2, BAR_H+8);

  if(levelMode==0){
    // ---- bolla per piani orizzontali ----
    int cx=W/2, cy=BAR_H+96, R=56;
    canvas.fillCircle(cx,cy,R+3,0x0841);
    canvas.drawCircle(cx,cy,R,TFT_DARKGREY);
    canvas.drawCircle(cx,cy,R*2/3,0x3186);
    canvas.drawCircle(cx,cy,R/3,0x3186);
    canvas.drawLine(cx-R,cy,cx+R,cy,0x3186);
    canvas.drawLine(cx,cy-R,cx,cy+R,0x3186);
    int bx=cx+(int)(ay*R*1.6f), by=cy+(int)(ax*R*1.6f);
    bx=constrain(bx,cx-R,cx+R); by=constrain(by,cy-R,cy+R);
    float d=sqrtf((float)(bx-cx)*(bx-cx)+(by-cy)*(by-cy));
    uint16_t bc = d<8?TFT_GREEN:(d<R/3?TFT_CYAN:TFT_ORANGE);
    canvas.fillCircle(bx,by,11,bc); canvas.drawCircle(bx,by,11,TFT_WHITE);
    canvas.drawCircle(cx,cy,12,0x528A);
    float angX = atan2f(ax, az)*57.2958f;   // inclinazione asse corto
    float angY = atan2f(ay, az)*57.2958f;    // inclinazione asse lungo
    canvas.setTextColor(d<8?TFT_GREEN:TFT_WHITE, COL_BG);
    canvas.drawString(d<8?"IN BOLLA":"inclina", cx, cy+R+16);
    canvas.setTextColor(TFT_WHITE,COL_BG); char b[24];
    sprintf(b,"X %+.1f   Y %+.1f", angX, angY);
    canvas.drawString(b, cx, H-14);
  } else {
    // ---- inclinometro: angolo dell'asse lungo dall'orizzontale ----
    float ang = atan2f(ay, sqrtf(ax*ax+az*az))*57.2958f;  // 0 = orizz, 90 = verticale
    lastAng = ang;
    float shown = ang - (angTared?angOffset:0.0f);
    // numero grande
    canvas.setTextFont(&fonts::Font4);
    canvas.setTextColor(fabsf(shown)<0.5f?TFT_GREEN:TFT_WHITE, COL_BG);
    char nb[12]; sprintf(nb,"%.1f", shown);
    canvas.drawString(nb, W/2, BAR_H+34);
    canvas.setTextFont(&fonts::Font0); canvas.setTextColor(TFT_DARKGREY,COL_BG);
    canvas.drawString("gradi (90=verticale)", W/2, BAR_H+54);
    // goniometro (semicerchio verso l'alto, 0 = su)
    int cx=W/2, cy=BAR_H+150, R=56;
    canvas.drawLine(cx-R-2,cy,cx+R+2,cy,0x3186);
    for(int a=-90;a<=90;a+=15){
      float rad=a*0.017453f; int len=(a%45==0)?10:6;
      int x0=cx+(int)((R-len)*sinf(rad)), y0=cy-(int)((R-len)*cosf(rad));
      int x1=cx+(int)(R*sinf(rad)),       y1=cy-(int)(R*cosf(rad));
      canvas.drawLine(x0,y0,x1,y1,0x6B4D);
    }
    float rr=shown; if(rr>90)rr=90; if(rr<-90)rr=-90;
    float rad=rr*0.017453f;
    int ex=cx+(int)(R*sinf(rad)), ey=cy-(int)(R*cosf(rad));
    uint16_t nc = angTared?TFT_ORANGE:TFT_GREEN;
    canvas.drawLine(cx,cy,ex,ey,nc); canvas.drawLine(cx-1,cy,ex,ey,nc);
    canvas.fillCircle(cx,cy,4,TFT_WHITE);
    canvas.setTextColor(TFT_CYAN,COL_BG);
    canvas.drawString(angTared?"tocca: annulla zero":"tocca: azzera", W/2, H-12);
  }
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
// ================= PAGINA WIFI: LISTA / CANALI / MISURA / RETE =================
// KEY2 cambia vista. Le scansioni sono asincrone (WiFi.scanNetworks(true)) e le
// raccoglie wifiPoll() dal loop: la pagina resta reattiva mentre la radio cerca.
enum { WV_LIST, WV_CHAN, WV_METER, WV_NET };
const int WIFI_VIEWS = 4;
const char* WIFI_VIEW_NAME[] = { "RETI", "CANALI", "MISURA", "CONNESSIONE" };
int  wifiView = WV_LIST;
int  wifiSel = -1;          // rete aperta nei dettagli (indice in wNets), -1 = lista
int  wifiPg = 0;            // pagina della lista
const int WIFI_ROWS = 7;
uint32_t wifiScanAt = 0;   // quando e' finita l'ultima scansione
bool wifiRadioMine = false; // la radio l'ho accesa io (scansione/misura): la spengo uscendo
TBtn wBtnMeter = { 8,   H-66, 56, 24, "MISURA",   0x2A69 };
TBtn wBtnBack  = { 71,  H-66, 56, 24, "INDIETRO", 0x4208 };

// --- misura del segnale di una rete ---
String   mTarget = ""; uint8_t mBssid[6]; bool mHaveBssid = false; uint8_t mCh = 0;
int8_t   mHist[60]; int mHistN = 0;          // ultimi campioni (dBm, -127 = non vista)
int      mMin = 0, mMax = -127; long mSum = 0; int mCnt = 0, mLost = 0;
uint32_t mNextScan = 0; bool mScanning = false;

// --- prova di connessione ---
struct NetTest {
  int stage = 0;          // 0 mai fatta, 1 in corso, 2 finita
  bool connected = false; String why = "";
  String ip, gw, dns; int rssi = 0, ch = 0;
  int pingGw = -1, lossGw = 0, ping8 = -1, loss8 = 0, dnsMs = -1, httpMs = -1; bool internet = false;
} nt;

const char* encName(uint8_t e){
  switch (e){
    case WIFI_AUTH_OPEN: return "aperta";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-Ent";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
    default: return "altro";
  }
}
int rssiPct(int rssi){ return constrain(2 * (rssi + 100), 0, 100); }
uint16_t rssiCol(int rssi){ return rssi > -55 ? TFT_GREEN : rssi > -67 ? TFT_YELLOW : rssi > -78 ? TFT_ORANGE : TFT_RED; }
String netName(int i){ return wNets[i].ssid.length() ? wNets[i].ssid : String("(nascosta)"); }

// copia i risultati della scansione nella tabella, ordinati dal segnale piu' forte
void wifiCollect(int n){
  int k = 0;
  for (int i = 0; i < n && k < MAX_WNETS; i++, k++){
    wNets[k].ssid = WiFi.SSID(i); wNets[k].rssi = WiFi.RSSI(i);
    wNets[k].ch = WiFi.channel(i); wNets[k].enc = WiFi.encryptionType(i);
    uint8_t* b = WiFi.BSSID(i); if (b) memcpy(wNets[k].bssid, b, 6);
  }
  for (int i = 0; i < k; i++) for (int j = i + 1; j < k; j++)
    if (wNets[j].rssi > wNets[i].rssi){ WNet t = wNets[i]; wNets[i] = wNets[j]; wNets[j] = t; }
  wifiN = k; wifiScanAt = millis();
  if (wifiSel >= wifiN) wifiSel = -1;
  if (wifiPg * WIFI_ROWS >= max(wifiN, 1)) wifiPg = 0;
}
void wifiScanStart(){
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
  WiFi.mode(WIFI_STA); WiFi.disconnect(); wifiRadioMine = true;
  WiFi.scanNetworks(true);
  wifiN = -1; wifiSel = -1;
}
// aspetta (max 6 s) che finisca una scansione asincrona in corso, per chi usa la radio dopo
void wifiScanWait(){
  uint32_t t0 = millis();
  while (WiFi.scanComplete() == WIFI_SCAN_RUNNING && millis() - t0 < 6000) delay(50);
  WiFi.scanDelete(); mScanning = false;
}
void wifiRadioOff(){
  if (!wifiRadioMine) return;
  wifiScanWait(); WiFi.mode(WIFI_OFF); wifiRadioMine = false;
}
void meterSetTarget(int i){
  mTarget = wNets[i].ssid; memcpy(mBssid, wNets[i].bssid, 6); mHaveBssid = true; mCh = wNets[i].ch;
  mHistN = 0; mMin = 0; mMax = -127; mSum = 0; mCnt = 0; mLost = 0; mNextScan = 0;
}
void meterAutoTarget(){   // senza scelta: la rete salvata se c'e', altrimenti la piu' forte
  if (mTarget.length() || wifiN <= 0) return;
  for (int i = 0; i < wifiN; i++) if (wNets[i].ssid == gWifiSsid && gWifiSsid.length()){ meterSetTarget(i); return; }
  meterSetTarget(0);
}
void meterSample(int rssi){
  if (mHistN < 60) mHist[mHistN++] = rssi;
  else { memmove(mHist, mHist + 1, 59); mHist[59] = rssi; }
  if (rssi <= -127){ mLost++; return; }
  if (rssi < mMin || mCnt == 0) mMin = rssi;
  if (rssi > mMax) mMax = rssi;
  mSum += rssi; mCnt++;
}

// chiamata dal loop: raccoglie le scansioni asincrone (lista e misura)
void wifiPoll(){
  int r = WiFi.scanComplete();
  if (mScanning){
    if (r == WIFI_SCAN_RUNNING) return;
    mScanning = false;
    int best = -127;
    for (int i = 0; i < r; i++){
      bool same = mHaveBssid ? memcmp(WiFi.BSSID(i), mBssid, 6) == 0 : WiFi.SSID(i) == mTarget;
      if (same && WiFi.RSSI(i) > best){ best = WiFi.RSSI(i); mCh = WiFi.channel(i); }
    }
    WiFi.scanDelete();
    meterSample(best);
    mNextScan = millis() + 250;
    return;
  }
  if (wifiN == -1 && r != WIFI_SCAN_RUNNING){
    if (r >= 0) wifiCollect(r); else wifiN = 0;
    WiFi.scanDelete();
    Serial.printf("[WiFi] %d reti\n", wifiN);
    if (!(page == PG_WIFI && wifiView == WV_METER)){ WiFi.mode(WIFI_OFF); wifiRadioMine = false; }
    meterAutoTarget();
    return;
  }
  // misura: una scansione rapida solo sul canale della rete (~120 ms) ogni ~400 ms
  if (page == PG_WIFI && wifiView == WV_METER && screenOn && mTarget.length() && wifiN != -1 && millis() > mNextScan){
    if (!wifiRadioMine){ WiFi.mode(WIFI_STA); WiFi.disconnect(); wifiRadioMine = true; }
    if (WiFi.scanNetworks(true, true, false, 120, mCh) == WIFI_SCAN_RUNNING) mScanning = true;
    else mNextScan = millis() + 1000;
  }
}

// --- prova di connessione: ping (ESP-IDF ping_sock), DNS, pagina di test di Google ---
SemaphoreHandle_t pingSem = nullptr;
struct PingAcc { int ok; uint32_t sum; };
void pingOnOk(esp_ping_handle_t h, void* a){
  uint32_t t = 0; esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &t, sizeof(t));
  PingAcc* p = (PingAcc*)a; p->ok++; p->sum += t;
}
void pingOnEnd(esp_ping_handle_t h, void* a){ xSemaphoreGive(pingSem); }
// media in ms (-1 se nessuna risposta); loss = pacchetti persi su count
int pingHost(IPAddress ip, int count, int* loss){
  if (!pingSem) pingSem = xSemaphoreCreateBinary();
  PingAcc acc = {0, 0};
  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  IP_ADDR4(&cfg.target_addr, ip[0], ip[1], ip[2], ip[3]);
  cfg.count = count; cfg.interval_ms = 200; cfg.timeout_ms = 1000;
  esp_ping_callbacks_t cbs = {};
  cbs.cb_args = &acc; cbs.on_ping_success = pingOnOk; cbs.on_ping_end = pingOnEnd;
  esp_ping_handle_t h;
  if (esp_ping_new_session(&cfg, &cbs, &h) != ESP_OK){ *loss = count; return -1; }
  esp_ping_start(h);
  xSemaphoreTake(pingSem, pdMS_TO_TICKS(count * 1300 + 1000));
  esp_ping_stop(h); esp_ping_delete_session(h);
  *loss = count - acc.ok;
  return acc.ok ? (int)(acc.sum / acc.ok) : -1;
}
void netTestRun(){
  nt = NetTest(); nt.stage = 1;
  if (gWifiSsid.length() == 0){ nt.stage = 2; nt.why = "nessuna rete salvata"; render(); return; }
  wifiScanWait(); render();
  if (!appWifiConnect(15000)){
    int st = WiFi.status();
    nt.why = st == WL_NO_SSID_AVAIL ? "rete non trovata" : st == WL_CONNECT_FAILED ? "password errata?" : "timeout";
    WiFi.mode(WIFI_OFF); nt.stage = 2; render(); return;
  }
  nt.connected = true;
  nt.ip = WiFi.localIP().toString(); nt.gw = WiFi.gatewayIP().toString(); nt.dns = WiFi.dnsIP().toString();
  nt.rssi = WiFi.RSSI(); nt.ch = WiFi.channel();
  render();
  nt.pingGw = pingHost(WiFi.gatewayIP(), 5, &nt.lossGw); render();
  IPAddress g8(8, 8, 8, 8);
  nt.ping8 = pingHost(g8, 5, &nt.loss8); render();
  IPAddress res; uint32_t t0 = millis();
  if (WiFi.hostByName("www.google.com", res)) nt.dnsMs = millis() - t0;
  render();
  { HTTPClient http; t0 = millis();
    if (http.begin("http://connectivitycheck.gstatic.com/generate_204")){
      http.setTimeout(5000);
      int code = http.GET();
      if (code == 204){ nt.internet = true; nt.httpMs = millis() - t0; }
      http.end();
    }
  }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  nt.stage = 2;
}

// ---------------- disegno ----------------
void wifiRow(int y, const char* label, const String& value, uint16_t col){
  canvas.setTextDatum(top_left);  canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString(label, 6, y);
  canvas.setTextDatum(top_right); canvas.setTextColor(col, COL_BG);       canvas.drawString(value.c_str(), W-6, y);
  canvas.setTextDatum(top_left);
}
void wifiCenter(const char* s, int y, uint16_t col){
  canvas.setTextDatum(middle_center); canvas.setTextColor(col, COL_BG); canvas.drawString(s, W/2, y); canvas.setTextDatum(top_left);
}

void renderWifiDetail(int y0){
  WNet& n = wNets[wifiSel];
  String nm = netName(wifiSel);
  bool mine = n.ssid.length() && n.ssid == gWifiSsid;
  canvas.setTextColor(mine ? COL_ACCENT : TFT_WHITE, COL_BG);
  canvas.setTextDatum(top_left);
  canvas.drawString(nm.substring(0, 21).c_str(), 6, y0);
  if (nm.length() > 21) canvas.drawString(nm.substring(21, 42).c_str(), 6, y0 + 10);
  int y = y0 + 26;
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(rssiCol(n.rssi), COL_BG);
  canvas.drawString((String(n.rssi) + " dBm").c_str(), 6, y);
  canvas.setTextFont(&fonts::Font0);
  y += 30;
  canvas.fillRect(6, y, W - 12, 6, COL_PANEL); canvas.fillRect(6, y, (W - 12) * rssiPct(n.rssi) / 100, 6, rssiCol(n.rssi));
  y += 12;
  wifiRow(y, "Qualita'", String(rssiPct(n.rssi)) + " %", TFT_WHITE); y += 13;
  wifiRow(y, "Canale", String(n.ch) + (n.ch <= 14 ? "  2,4 GHz" : "  5 GHz"), TFT_WHITE); y += 13;
  wifiRow(y, "Sicurezza", encName(n.enc), n.enc == WIFI_AUTH_OPEN ? TFT_ORANGE : TFT_WHITE); y += 13;
  char b[20]; snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", n.bssid[0], n.bssid[1], n.bssid[2], n.bssid[3], n.bssid[4], n.bssid[5]);
  canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("BSSID", 6, y); y += 10;
  canvas.setTextColor(TFT_WHITE, COL_BG); canvas.drawString(b, 6, y); y += 13;
  if (mine){ canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString("rete salvata sul Nesso", 6, y); }
  drawBtn(wBtnMeter); drawBtn(wBtnBack);
}

void renderWifiList(int y0){
  if (wifiSel >= 0 && wifiSel < wifiN){ renderWifiDetail(y0); return; }
  if (wifiN == -2){ wifiCenter("tocca qui per cercare", H/2 - 10, TFT_WHITE); return; }
  if (wifiN == -1){ wifiCenter("scansione...", H/2 - 10, TFT_YELLOW); return; }
  if (wifiN == 0){ wifiCenter("nessuna rete trovata", H/2 - 10, COL_MUTED); return; }
  int pages = (wifiN + WIFI_ROWS - 1) / WIFI_ROWS;
  for (int r = 0; r < WIFI_ROWS; r++){
    int i = wifiPg * WIFI_ROWS + r; if (i >= wifiN) break;
    WNet& n = wNets[i];
    int y = y0 + r * 23;
    bool mine = n.ssid.length() && n.ssid == gWifiSsid;
    canvas.fillRoundRect(2, y, W - 4, 21, 3, mine ? 0x0A69 : COL_PANEL);
    signalBars(5, y + 4, n.rssi);
    canvas.setTextDatum(top_left);
    canvas.setTextColor(mine ? COL_ACCENT : TFT_WHITE, mine ? 0x0A69 : COL_PANEL);
    canvas.drawString(netName(i).substring(0, 16).c_str(), 27, y + 2);
    char b[24]; snprintf(b, sizeof(b), "c%d %s %d", n.ch, encName(n.enc), n.rssi);
    canvas.setTextColor(COL_MUTED, mine ? 0x0A69 : COL_PANEL);
    canvas.drawString(b, 27, y + 11);
  }
  if (pages > 1){
    char b[12]; snprintf(b, sizeof(b), "< %d/%d >", wifiPg + 1, pages);
    wifiCenter(b, H - 26, TFT_WHITE);
  }
}

void renderWifiChan(int y0){
  if (wifiN <= 0){ wifiCenter(wifiN == -1 ? "scansione..." : "tocca per cercare", H/2 - 10, wifiN == -1 ? TFT_YELLOW : TFT_WHITE); return; }
  // grafico "a colline": ogni rete occupa ~5 canali (20 MHz) centrati sul suo
  const int gx = 14, gw = W - 20, gy = y0 + 4, gh = 92;
  auto chX = [&](float ch){ return gx + (ch - 1) * gw / 12.0f; };
  auto dbY = [&](int db){ return gy + gh - (constrain(db, -95, -30) + 95) * gh / 65; };
  for (int db = -90; db <= -40; db += 25){ canvas.drawFastHLine(gx, dbY(db), gw, COL_LINE); }
  const uint16_t pal[] = { 0x5DDF, 0xFD20, 0x87F0, 0xF81F, 0xFFE0, 0x07FF, 0xFB56, 0xB7E0 };
  for (int i = wifiN - 1; i >= 0; i--){   // le piu' forti disegnate per ultime, sopra
    WNet& n = wNets[i]; if (n.ch < 1 || n.ch > 13) continue;
    bool mine = n.ssid.length() && n.ssid == gWifiSsid;
    uint16_t c = mine ? COL_ACCENT : pal[i % 8];
    int px = -1, py = 0;
    for (float d = -2; d <= 2.001f; d += 0.25f){
      float hgt = 1 - (d * d) / 4.0f;                       // parabola
      int x = chX(n.ch + d), y = gy + gh - (int)((dbY(n.rssi) - (gy + gh)) * -hgt);
      if (x < gx || x > gx + gw){ px = -1; continue; }
      if (px >= 0) canvas.drawLine(px, py, x, y, c);
      if (mine && px >= 0) canvas.drawLine(px, py + 1, x, y + 1, c);
      px = x; py = y;
    }
  }
  canvas.drawFastHLine(gx, gy + gh, gw, COL_MUTED);
  canvas.setTextDatum(top_center); canvas.setTextColor(COL_MUTED, COL_BG);
  for (int ch = 1; ch <= 13; ch += (ch == 1 ? 5 : ch == 11 ? 2 : 5)) canvas.drawString(String(ch).c_str(), chX(ch), gy + gh + 2);
  // quante reti per canale e canale consigliato (1, 6, 11 non si sovrappongono)
  int cnt[14] = {0}; for (int i = 0; i < wifiN; i++) if (wNets[i].ch >= 1 && wNets[i].ch <= 13) cnt[wNets[i].ch]++;
  int bestCh = 1; float bestScore = 1e9;
  for (int c : {1, 6, 11}){
    float s = 0;
    for (int i = 0; i < wifiN; i++){
      int d = abs(wNets[i].ch - c); if (d > 4) continue;
      s += (5 - d) / 5.0f * (wNets[i].rssi + 100);
    }
    if (s < bestScore){ bestScore = s; bestCh = c; }
  }
  int y = gy + gh + 16;
  wifiRow(y, "reti su 1 / 6 / 11", (String(cnt[1]) + " / " + cnt[6] + " / " + cnt[11]), TFT_WHITE); y += 13;
  int myCh = 0; for (int i = 0; i < wifiN; i++) if (wNets[i].ssid.length() && wNets[i].ssid == gWifiSsid){ myCh = wNets[i].ch; break; }
  if (myCh){ wifiRow(y, "la tua rete", "canale " + String(myCh), COL_ACCENT); y += 13; }
  wifiRow(y, "consigliato", "canale " + String(bestCh), TFT_GREEN);
}

void renderWifiMeter(int y0){
  if (!mTarget.length() && !mHaveBssid){
    wifiCenter(wifiN == -1 ? "scansione..." : "scegli una rete", H/2 - 16, TFT_WHITE);
    wifiCenter("dalla lista: MISURA", H/2, COL_MUTED);
    return;
  }
  String nm = mTarget.length() ? mTarget : String("(nascosta)");
  wifiCenter(nm.substring(0, 21).c_str(), y0 + 4, COL_ACCENT);
  int cur = mHistN ? mHist[mHistN - 1] : -127;
  canvas.setTextDatum(middle_center);
  if (cur > -127){
    canvas.setTextFont(&fonts::Font7); canvas.setTextColor(rssiCol(cur), COL_BG);
    canvas.drawString(String(cur).c_str(), W/2, y0 + 40);
    canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG);
    char b[20]; snprintf(b, sizeof(b), "dBm  -  %d%%  -  c%d", rssiPct(cur), mCh);
    canvas.drawString(b, W/2, y0 + 72);
  } else {
    canvas.setTextFont(&fonts::Font4); canvas.setTextColor(mHistN ? TFT_RED : TFT_YELLOW, COL_BG);
    canvas.drawString(mHistN ? "persa" : "...", W/2, y0 + 40);
    canvas.setTextFont(&fonts::Font0);
  }
  // grafico degli ultimi 60 campioni
  const int gx = 4, gw = W - 8, gy = y0 + 84, gh = 56;
  canvas.drawRect(gx, gy, gw, gh, COL_LINE);
  for (int db = -80; db <= -50; db += 15){ int yy = gy + gh - (db + 100) * gh / 70; canvas.drawFastHLine(gx + 1, yy, gw - 2, 0x2124); }
  int px = -1, py = 0;
  for (int i = 0; i < mHistN; i++){
    int x = gx + 1 + i * (gw - 3) / 59;
    if (mHist[i] <= -127){ canvas.drawFastVLine(x, gy + gh - 4, 3, TFT_RED); px = -1; continue; }
    int y = gy + gh - 1 - (constrain((int)mHist[i], -100, -30) + 100) * (gh - 2) / 70;
    if (px >= 0) canvas.drawLine(px, py, x, y, rssiCol(mHist[i]));
    px = x; py = y;
  }
  int y = gy + gh + 4;
  if (mCnt){
    char b[24]; snprintf(b, sizeof(b), "%d / %d / %d", mMin, (int)(mSum / mCnt), mMax);
    wifiRow(y, "min / media / max", b, TFT_WHITE);
    if (mLost){ y += 11; wifiRow(y, "campioni persi", String(mLost), TFT_ORANGE); }
  }
}

void renderWifiNet(int y0){
  int y = y0;
  wifiRow(y, "Rete", gWifiSsid.length() ? gWifiSsid.substring(0, 14) : String("nessuna"), gWifiSsid.length() ? COL_ACCENT : TFT_ORANGE); y += 14;
  if (nt.stage == 0){ wifiCenter("tocca per provare", H/2, TFT_WHITE); wifiCenter("la connessione", H/2 + 12, TFT_WHITE); return; }
  if (!nt.connected){
    wifiRow(y, "Stato", nt.stage == 1 ? String("connessione...") : String(String("fallita: ") + nt.why), nt.stage == 1 ? TFT_YELLOW : TFT_RED);
    return;
  }
  wifiRow(y, "Stato", "connesso", TFT_GREEN); y += 13;
  wifiRow(y, "Segnale", String(nt.rssi) + " dBm  c" + nt.ch, rssiCol(nt.rssi)); y += 13;
  wifiRow(y, "IP", nt.ip, TFT_WHITE); y += 13;
  wifiRow(y, "Router", nt.gw, TFT_WHITE); y += 13;
  wifiRow(y, "DNS", nt.dns, TFT_WHITE); y += 17;
  auto pingStr = [](int ms, int loss, bool done) -> String {
    if (!done) return String("...");
    if (ms < 0) return String("nessuna risposta");
    String s = String(ms) + " ms";
    if (loss) s += " (" + String(loss) + "/5 persi)";
    return s;
  };
  bool fin = nt.stage == 2;
  wifiRow(y, "Ping router", pingStr(nt.pingGw, nt.lossGw, nt.pingGw >= 0 || nt.ping8 >= 0 || nt.dnsMs >= 0 || fin),
          nt.pingGw < 0 ? TFT_ORANGE : nt.pingGw < 20 ? TFT_GREEN : TFT_YELLOW); y += 13;
  wifiRow(y, "Ping 8.8.8.8", pingStr(nt.ping8, nt.loss8, nt.dnsMs >= 0 || fin),
          nt.ping8 < 0 ? TFT_ORANGE : nt.ping8 < 60 ? TFT_GREEN : TFT_YELLOW); y += 13;
  wifiRow(y, "DNS google", nt.dnsMs >= 0 ? String(String(nt.dnsMs) + " ms") : String(fin ? "errore" : "..."), nt.dnsMs >= 0 ? TFT_WHITE : TFT_ORANGE); y += 17;
  if (fin){
    canvas.setTextFont(&fonts::Font2);
    wifiCenter(nt.internet ? "Internet OK" : "Niente internet", y + 6, nt.internet ? TFT_GREEN : TFT_RED);
    canvas.setTextFont(&fonts::Font0);
    if (nt.internet) wifiCenter((String(nt.httpMs) + " ms").c_str(), y + 20, COL_MUTED);
  } else wifiCenter("prova in corso...", y + 6, TFT_YELLOW);
}

void renderWifi(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0);
  char t[30];
  if (wifiView == WV_LIST && wifiN > 0 && wifiSel < 0) snprintf(t, sizeof(t), "%s (%d)  %d/%d", WIFI_VIEW_NAME[wifiView], wifiN, wifiView + 1, WIFI_VIEWS);
  else snprintf(t, sizeof(t), "%s  %d/%d", WIFI_VIEW_NAME[wifiView], wifiView + 1, WIFI_VIEWS);
  wifiCenter(t, BAR_H + 8, COL_ACCENT);
  int y0 = BAR_H + 18;
  switch (wifiView){
    case WV_LIST:  renderWifiList(y0);  break;
    case WV_CHAN:  renderWifiChan(y0);  break;
    case WV_METER: renderWifiMeter(y0); break;
    case WV_NET:   renderWifiNet(y0);   break;
  }
  canvas.setTextFont(&fonts::Font0);
  const char* hint =
    wifiView == WV_LIST  ? (wifiSel >= 0 ? "" : "tocca titolo: cerca") :
    wifiView == WV_CHAN  ? "tocco: nuova scansione" :
    wifiView == WV_METER ? "tocco: azzera" :
                           (nt.stage == 1 ? "" : "tocco: prova");
  wifiCenter(hint, H - 12, COL_MUTED);
  canvas.pushSprite(0, 0);
}

void wifiKey2(){
  wifiView = (wifiView + 1) % WIFI_VIEWS;
  if (wifiView == WV_CHAN && wifiN == -2) wifiScanStart();
  if (wifiView == WV_METER) meterAutoTarget();
  if (wifiView != WV_METER && !mScanning && wifiN != -1 && wifiRadioMine){ wifiRadioOff(); }
}
void wifiTap(int x, int y){
  switch (wifiView){
    case WV_LIST:
      if (wifiSel >= 0){
        if (hit(wBtnMeter, x, y)){ meterSetTarget(wifiSel); wifiSel = -1; wifiView = WV_METER; }
        else if (hit(wBtnBack, x, y)) wifiSel = -1;
        return;
      }
      if (y < BAR_H + 16 || wifiN <= 0){ wifiScanStart(); return; }
      if (y >= H - 36){   // pagine della lista: meta' sinistra indietro, destra avanti
        int pages = (wifiN + WIFI_ROWS - 1) / WIFI_ROWS;
        if (pages > 1) wifiPg = x < W/2 ? (wifiPg + pages - 1) % pages : (wifiPg + 1) % pages;
        return;
      }
      { int r = (y - (BAR_H + 18)) / 23; int i = wifiPg * WIFI_ROWS + r;
        if (r >= 0 && r < WIFI_ROWS && i < wifiN) wifiSel = i; }
      return;
    case WV_CHAN:  wifiScanStart(); return;
    case WV_METER: mHistN = 0; mMin = 0; mMax = -127; mSum = 0; mCnt = 0; mLost = 0; return;
    case WV_NET:   if (nt.stage != 1) netTestRun(); return;
  }
}
void drawPower(int cx,int cy,int r,uint16_t c){
  canvas.drawCircle(cx,cy,r,c);
  canvas.drawCircle(cx,cy,r-1,c);
  canvas.fillRect(cx-3,cy-r-1,6,4,TFT_RED);   // notch in alto (anello aperto)
  canvas.fillRect(cx-1,cy-r+1,3,r/2+3,c);     // barra verticale
}
void renderIr(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  // hint sul comando alternativo (KEY2 commuta)
  canvas.setTextColor(COL_MUTED,COL_BG);
  canvas.drawString(irMode ? "KEY2 = spegni" : "KEY2 = accendi", W/2, BAR_H+10);
  // grande pulsante "power": rosso = spegni, verde = accendi
  uint16_t ring = irMode ? TFT_DARKGREEN : TFT_RED;
  canvas.fillCircle(IR_CX,IR_CY,IR_CR,ring); canvas.drawCircle(IR_CX,IR_CY,IR_CR,TFT_WHITE);
  drawPower(IR_CX,IR_CY,22,TFT_WHITE);
  canvas.setTextColor(TFT_WHITE,COL_BG);  canvas.drawString(irMode?"ACCENDI TV":"SPEGNI TV", IR_CX, IR_CY+IR_CR+14);
  canvas.setTextColor(COL_MUTED,COL_BG);  canvas.drawString("tocca = invia", IR_CX, IR_CY+IR_CR+28);
  // marche supportate
  canvas.setTextColor(COL_MUTED,COL_BG);
  canvas.drawString("Samsung  LG  Sony", W/2, H-50);
  canvas.drawString("Panasonic  Hisense", W/2, H-38);
  // feedback invio
  canvas.setTextColor(COL_ACCENT,COL_BG); canvas.drawString(irState, W/2, H-18);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
// ================= PAGINA LORA: CHAT / NODI / RADIO / RICERCA =================
enum { LV_CHAT, LV_NODES, LV_RADIO, LV_SCAN };
const int LORA_VIEWS = 4;
const char* LORA_VIEW_NAME[] = { "CHAT", "NODI", "RADIO", "RICERCA PRESET" };
int loraView = LV_CHAT;
int loraPg = 0;                // pagina di chat/nodi
bool loraPicker = false;       // scelta della frase da mandare
const char* loraNote = ""; uint32_t loraNoteAt = 0;
TBtn lBtnSend = { 8, H-34, W-16, 20, "INVIA", 0x2A69 };
const char* PHRASES[] = { "Ciao!", "Ricevuto", "Mi senti?", "Tutto ok", "Arrivo", "Sono qui" };   // "Sono qui" + coordinate GPS
const int NPHRASES = 6;

// ricerca automatica: 25 s per preset, poi resta su quello con piu' traffico
int scanStep = 0, scanPrev = 0; uint32_t scanAt = 0;
const uint32_t SCAN_DWELL = 25000;
void loraScanStart(){
  if (!loraReady) loraInit();
  for (int i = 0; i < NUM_PRESETS; i++){ scanPkts[i] = 0; scanBest[i] = -200; }
  scanPrev = presetIdx; scanStep = 0; scanRun = true; scanAt = millis();
  applyPreset(0);
}
void loraScanPoll(){
  if (!scanRun || millis() - scanAt < SCAN_DWELL) return;
  scanStep++; scanAt = millis();
  if (scanStep < NUM_PRESETS){ applyPreset(scanStep); return; }
  scanRun = false;
  int best = -1; for (int i = 0; i < NUM_PRESETS; i++) if (scanPkts[i] > 0 && (best < 0 || scanPkts[i] > scanPkts[best])) best = i;
  if (best >= 0){ applyPreset(best); meshSavePreset(); loraNote = "preset impostato!"; }
  else { applyPreset(scanPrev); loraNote = "nessun traffico sentito"; }
  loraNoteAt = millis(); M5.Speaker.tone(2200, 80);
}

String agoStr(uint32_t ms){
  uint32_t s = (millis() - ms) / 1000;
  if (s < 60) return String(s) + "s";
  if (s < 3600) return String(s / 60) + "m";
  return String(s / 3600) + "h";
}
uint16_t loraRssiCol(int r){ return r > -90 ? TFT_GREEN : r > -105 ? TFT_YELLOW : r > -115 ? TFT_ORANGE : TFT_RED; }
void loraText(const String& s, int x, int y, uint16_t col){ canvas.setTextDatum(top_left); canvas.setTextColor(col, COL_BG); canvas.drawString(s.c_str(), x, y); }
void loraCenter(const String& s, int y, uint16_t col){ canvas.setTextDatum(middle_center); canvas.setTextColor(col, COL_BG); canvas.drawString(s.c_str(), W/2, y); canvas.setTextDatum(top_left); }

void renderLoraPicker(int y0){
  loraCenter("cosa mandi?", y0 + 4, TFT_WHITE);
  for (int i = 0; i < NPHRASES; i++){
    TBtn b = { 6 + (i % 2) * 63, y0 + 16 + (i / 2) * 32, 60, 28, PHRASES[i], 0x2A69 };
    drawBtn(b);
  }
  TBtn c = { 8, y0 + 16 + 3 * 32 + 4, W - 16, 22, "ANNULLA", 0x4208 }; drawBtn(c);
  loraCenter(String("canale: ") + mch[sendCh].name, y0 + 16 + 3 * 32 + 38, COL_MUTED);
}

void renderLoraChat(int y0){
  if (loraPicker){ renderLoraPicker(y0); return; }
  if (!loraOk){ loraCenter("SX1262 KO - antenna?", H/2 - 20, TFT_RED); drawBtn(lBtnSend); return; }
  if (mmsgN == 0){
    loraCenter("in ascolto...", H/2 - 30, COL_MUTED);
    loraCenter(String(PRESETS[presetIdx].name) + " " + String(curFreq, 3), H/2 - 16, COL_LINE);
    drawBtn(lBtnSend); return;
  }
  // dal piu' recente, finche' c'e' spazio sopra il pulsante INVIA
  int y = y0, i = loraPg;
  while (i < mmsgN && y < H - 60){
    MMsg& m = mmsgs[i];
    char hdr[28]; struct tm* t = localtime(&m.at);
    String who = m.mine ? String("io") : nodeName(m.from);
    snprintf(hdr, sizeof(hdr), "%s %02d:%02d", who.c_str(), t ? t->tm_hour : 0, t ? t->tm_min : 0);
    loraText(hdr, 4, y, m.mine ? COL_ACCENT : TFT_GREEN);
    canvas.setTextDatum(top_right);
    if (m.mine){ canvas.setTextColor(m.relayed ? TFT_GREEN : COL_MUTED, COL_BG); canvas.drawString(m.relayed ? "ripetuto" : "inviato", W - 4, y); }
    else { canvas.setTextColor(loraRssiCol(m.rssi), COL_BG); canvas.drawString(String(m.rssi).c_str(), W - 4, y); }
    y += 10;
    String s = m.text;
    for (int k = 0; k < 3 && s.length() && y < H - 50; k++){ loraText(s.substring(0, 21), 4, y, TFT_WHITE); s = s.length() > 21 ? s.substring(21) : ""; y += 10; }
    y += 4; i++;
  }
  if (loraPg > 0 || i < mmsgN){
    char b[16]; snprintf(b, sizeof(b), "%s %d/%d %s", loraPg > 0 ? "<" : " ", loraPg + 1, mmsgN, i < mmsgN ? ">" : " ");
    loraCenter(b, H - 44, COL_MUTED);
  }
  drawBtn(lBtnSend);
}

void renderLoraNodes(int y0){
  if (mnodeN == 0){ loraCenter("nessun nodo sentito", H/2 - 20, COL_MUTED); return; }
  int idx[MAX_MNODES]; for (int i = 0; i < mnodeN; i++) idx[i] = i;   // dal piu' recente
  for (int i = 0; i < mnodeN; i++) for (int j = i + 1; j < mnodeN; j++) if (mnodes[idx[j]].heard > mnodes[idx[i]].heard){ int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
  const int ROWS = 7, pages = (mnodeN + ROWS - 1) / ROWS;
  if (loraPg >= pages) loraPg = 0;
  bool me = gps.location.isValid();
  for (int r = 0; r < ROWS; r++){
    int k = loraPg * ROWS + r; if (k >= mnodeN) break;
    MNode& n = mnodes[idx[k]];
    int y = y0 + r * 23;
    canvas.fillRoundRect(2, y, W - 4, 21, 3, COL_PANEL);
    canvas.setTextDatum(top_left); canvas.setTextColor(COL_ACCENT, COL_PANEL); canvas.drawString(n.sname, 5, y + 2);
    canvas.setTextColor(TFT_WHITE, COL_PANEL); canvas.drawString(String(n.lname).substring(0, 12).c_str(), 34, y + 2);
    canvas.setTextDatum(top_right); canvas.setTextColor(COL_MUTED, COL_PANEL); canvas.drawString(agoStr(n.heard).c_str(), W - 5, y + 2);
    char b[32]; int p = snprintf(b, sizeof(b), "%d %ddB", n.rssi, n.snr);
    if (n.hops >= 0) p += snprintf(b + p, sizeof(b) - p, " %dh", n.hops);
    if (n.bat > 0 && n.bat <= 100) p += snprintf(b + p, sizeof(b) - p, " %d%%", n.bat);
    canvas.setTextDatum(top_left); canvas.setTextColor(loraRssiCol(n.rssi), COL_PANEL); canvas.drawString(b, 5, y + 11);
    if (me && n.pos){
      double d = TinyGPSPlus::distanceBetween(gps.location.lat(), gps.location.lng(), n.lat * 1e-7, n.lon * 1e-7);
      char db[12]; if (d < 1000) snprintf(db, sizeof(db), "%.0fm", d); else snprintf(db, sizeof(db), "%.1fkm", d / 1000);
      canvas.setTextDatum(top_right); canvas.setTextColor(TFT_WHITE, COL_PANEL); canvas.drawString(db, W - 5, y + 11);
    } else if (n.pos){ canvas.setTextDatum(top_right); canvas.setTextColor(COL_MUTED, COL_PANEL); canvas.drawString("pos", W - 5, y + 11); }
  }
  if (pages > 1){ char b[12]; snprintf(b, sizeof(b), "< %d/%d >", loraPg + 1, pages); loraCenter(b, H - 26, TFT_WHITE); }
  canvas.setTextDatum(top_left);
}

void renderLoraRadio(int y0){
  canvas.setTextFont(&fonts::Font4);
  loraCenter(PRESETS[presetIdx].name, y0 + 10, loraOk ? TFT_GREEN : TFT_RED);
  canvas.setTextFont(&fonts::Font0);
  Preset& p = PRESETS[presetIdx];
  char b[40];
  snprintf(b, sizeof(b), "%.4f MHz  SF%d BW%.0f", curFreq, p.sf, p.bw); loraCenter(b, y0 + 28, TFT_WHITE);
  int y = y0 + 40;
  snprintf(b, sizeof(b), "!%08lx %s", (unsigned long)myNodeId, myShort); wifiRow(y, "io", b, COL_ACCENT); y += 12;
  for (int c = 0; c < MAX_MCH; c++){
    if (!mch[c].used) continue;
    snprintf(b, sizeof(b), "%s%s %02x", c == sendCh ? ">" : "", mch[c].name, mch[c].hash);
    wifiRow(y, c == 0 ? "canale 0" : (c == 1 ? "canale 1" : c == 2 ? "canale 2" : "canale 3"), b, c == sendCh ? TFT_GREEN : TFT_WHITE); y += 11;
  }
  y += 3;
  snprintf(b, sizeof(b), "%lu", (unsigned long)pktTot);               wifiRow(y, "pacchetti", b, TFT_WHITE); y += 11;
  snprintf(b, sizeof(b), "%lu", (unsigned long)pktMsg);               wifiRow(y, "messaggi", b, TFT_WHITE); y += 11;
  snprintf(b, sizeof(b), "%lu", (unsigned long)pktOther);             wifiRow(y, "altri canali", b, COL_MUTED); y += 11;
  snprintf(b, sizeof(b), "%lu", (unsigned long)pktCrc);               wifiRow(y, "errori CRC", b, pktCrc ? TFT_ORANGE : COL_MUTED); y += 11;
  snprintf(b, sizeof(b), "%d nodi", mnodeN);                          wifiRow(y, "sentiti", b, TFT_WHITE); y += 11;
  if (pktTot){ snprintf(b, sizeof(b), "%ld / %.1f", lastRssi, lastSnr); wifiRow(y, "ultimo RSSI/SNR", b, loraRssiCol(lastRssi)); y += 11; }
  snprintf(b, sizeof(b), "%.2f %% di 10", dutyPct());                 wifiRow(y, "trasmissione/ora", b, dutyPct() > 8 ? TFT_ORANGE : TFT_WHITE);
}

void renderLoraScan(int y0){
  int y = y0 + 4;
  for (int i = 0; i < NUM_PRESETS; i++){
    bool cur = scanRun && i == scanStep;
    char b[24];
    if (scanPkts[i] > 0) snprintf(b, sizeof(b), "%d pkt  %d", scanPkts[i], scanBest[i]);
    else strcpy(b, cur ? "ascolto..." : (scanRun && i > scanStep) ? "" : "-");
    canvas.setTextDatum(top_left); canvas.setTextColor(cur ? TFT_YELLOW : i == presetIdx && !scanRun ? TFT_GREEN : TFT_WHITE, COL_BG);
    canvas.drawString(PRESETS[i].name, 6, y);
    canvas.setTextDatum(top_right); canvas.setTextColor(scanPkts[i] ? loraRssiCol(scanBest[i]) : COL_MUTED, COL_BG);
    canvas.drawString(b, W - 6, y);
    y += 14;
  }
  y += 6;
  if (scanRun){
    uint32_t left = (NUM_PRESETS - scanStep - 1) * SCAN_DWELL + (SCAN_DWELL - (millis() - scanAt));
    loraCenter(String("ricerca: ") + (left / 1000) + " s", y + 6, TFT_YELLOW);
    canvas.fillRect(10, y + 16, (W - 20) * (millis() - scanAt) / SCAN_DWELL, 4, TFT_YELLOW);
  } else {
    loraCenter("ascolta ogni preset 25 s", y + 6, COL_MUTED);
    loraCenter("e tiene quello con", y + 18, COL_MUTED);
    loraCenter("piu' traffico", y + 30, COL_MUTED);
  }
}

void renderLora(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0);
  char t[30]; snprintf(t, sizeof(t), "%s  %d/%d", LORA_VIEW_NAME[loraView], loraView + 1, LORA_VIEWS);
  loraCenter(t, BAR_H + 8, COL_ACCENT);
  int y0 = BAR_H + 18;
  switch (loraView){
    case LV_CHAT:  renderLoraChat(y0);  break;
    case LV_NODES: renderLoraNodes(y0); break;
    case LV_RADIO: renderLoraRadio(y0); break;
    case LV_SCAN:  renderLoraScan(y0);  break;
  }
  if (loraNote[0] && millis() - loraNoteAt < 3000) loraCenter(loraNote, H - 44, TFT_YELLOW);
  const char* hint = loraView == LV_RADIO ? "tocco: cambia preset" :
                     loraView == LV_SCAN  ? (scanRun ? "tocco: ferma" : "tocco: avvia") :
                     loraView == LV_NODES ? "angoli: pagina" : "";
  if (hint[0]) loraCenter(hint, H - 12, COL_MUTED);
  canvas.pushSprite(0, 0);
}

void loraKey2(){ loraView = (loraView + 1) % LORA_VIEWS; loraPg = 0; loraPicker = false; }
void loraTap(int x, int y){
  int y0 = BAR_H + 18;
  switch (loraView){
    case LV_CHAT:
      if (loraPicker){
        for (int i = 0; i < NPHRASES; i++){
          TBtn b = { 6 + (i % 2) * 63, y0 + 16 + (i / 2) * 32, 60, 28, PHRASES[i], 0 };
          if (hit(b, x, y)){
            String txt = PHRASES[i];
            if (i == NPHRASES - 1){
              if (gps.location.isValid()) txt += ": " + String(gps.location.lat(), 5) + "," + String(gps.location.lng(), 5);
              else { loraNote = "serve il fix GPS"; loraNoteAt = millis(); return; }
            }
            loraPicker = false; loraPg = 0; render();
            bool ok = meshSendText(sendCh, txt);
            loraNote = ok ? "inviato" : loraTxErr; loraNoteAt = millis();
            return;
          }
        }
        TBtn c = { 8, y0 + 16 + 3 * 32 + 4, W - 16, 22, "", 0 };
        if (hit(c, x, y)) loraPicker = false;
        return;
      }
      if (hit(lBtnSend, x, y)){ loraPicker = true; return; }
      if (y > H - 56 && mmsgN > 0){   // riga della pagina: sinistra piu' recenti, destra piu' vecchi
        if (x < W/2) loraPg = max(0, loraPg - 3); else if (loraPg + 3 < mmsgN) loraPg += 3;
      }
      return;
    case LV_NODES:
      if (y >= H - 36){ int pages = (mnodeN + 6) / 7; if (pages > 1) loraPg = x < W/2 ? (loraPg + pages - 1) % pages : (loraPg + 1) % pages; }
      return;
    case LV_RADIO:
      if (y < BAR_H + 50){ applyPreset((presetIdx + 1) % NUM_PRESETS); meshSavePreset(); loraResetStats(); }
      return;
    case LV_SCAN:
      if (scanRun){ scanRun = false; applyPreset(scanPrev); } else loraScanStart();
      return;
  }
}
void renderSaver(){
  // --- SETUP 3/4: RISPARMIO ENERGETICO ---
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  canvas.setTextColor(COL_ACCENT,COL_BG); canvas.drawString("RISPARMIO", W/2, BAR_H+8);
  canvas.setTextColor(TFT_WHITE,COL_BG);  canvas.drawString("SPEGNI SCHERMO DOPO", W/2, BAR_H+30);
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(COL_ACCENT,COL_BG);
  canvas.drawString(SCR_TLABEL[scrIdx], W/2, 111);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED,COL_BG);
  canvas.drawString("backlight on/off:", W/2, H-46);
  canvas.drawString("luminosita' non regolabile", W/2, H-34);
  canvas.drawString("KEY2 = wifi", W/2, H-14);
  canvas.setTextDatum(top_left);
  drawBtn(scrMinus); drawBtn(scrPlus);
  canvas.pushSprite(0,0);
}
void renderSetBatt(){
  // --- SETUP 2/4: BATTERIA ---
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  canvas.setTextColor(COL_ACCENT,COL_BG); canvas.drawString("BATTERIA", W/2, BAR_H+8);
  canvas.setTextDatum(top_left);
  int mv = M5.Power.getBatteryVoltage();
  int bx=8,by=BAR_H+22,bw=W-54,bh=22;
  canvas.drawRoundRect(bx,by,bw,bh,3,TFT_WHITE); canvas.fillRect(bx+bw,by+6,3,bh-12,TFT_WHITE);
  uint16_t c=gLevel>50?TFT_GREEN:(gLevel>20?TFT_ORANGE:TFT_RED);
  if(gLevel>=0) canvas.fillRect(bx+2,by+2,constrain(gLevel,0,100)*(bw-4)/100,bh-4,c);
  canvas.setTextColor(TFT_WHITE,COL_BG); canvas.setCursor(bx+bw+8,by+7); canvas.printf("%d%%", gLevel);
  canvas.setCursor(8, by+40); canvas.printf("Carica   : %d %%", gLevel);
  canvas.setCursor(8, by+56); canvas.printf("Tensione : %d mV", mv);
  canvas.setCursor(8, by+72); canvas.printf("Ricarica : %s", gChg?"SI (USB)":"no");
  canvas.setCursor(8, by+88); canvas.printf("Stato    : %s", gChg?"in carica":(gLevel<20?"basso":"ok"));
  canvas.setTextColor(COL_MUTED,COL_BG); canvas.setTextDatum(middle_center);
  canvas.drawString("KEY2 = risparmio", W/2, H-14);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
void renderSetWifi(){
  // --- SETUP 4/4: WIFI (provisioning via BLE) ---
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  canvas.setTextColor(COL_ACCENT,COL_BG); canvas.drawString("WIFI (via BLE)", W/2, BAR_H+8);
  canvas.setTextDatum(top_left); canvas.setTextColor(TFT_WHITE,COL_BG);
  canvas.setCursor(6,BAR_H+26); canvas.print("Rete attuale:");
  canvas.setTextColor(TFT_CYAN,COL_BG);
  canvas.setCursor(6,BAR_H+40); canvas.print(gWifiSsid.length()?gWifiSsid:"(nessuna)");
  canvas.setTextColor(bleConnected?TFT_GREEN:COL_MUTED,COL_BG);
  canvas.setCursor(6,BAR_H+60); canvas.print(bleConnected?"telefono connesso":"in attesa di connessione BLE");
  canvas.setTextColor(COL_MUTED,COL_BG);
  canvas.setCursor(6,BAR_H+80);  canvas.print("Da telefono (nRF Connect /");
  canvas.setCursor(6,BAR_H+92);  canvas.print("LightBlue): connetti a");
  canvas.setCursor(6,BAR_H+104); canvas.print("\"Nesso N1\", scrivi SSID e");
  canvas.setCursor(6,BAR_H+116); canvas.print("poi PASSWORD per salvare.");
  canvas.setTextColor(COL_MUTED,COL_BG); canvas.setTextDatum(middle_center);
  canvas.drawString("tocco = dimentica rete", W/2, H-28);
  canvas.drawString("KEY2 = ora", W/2, H-14);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
void renderSetup(){
  canvas.fillSprite(COL_BG); statusBar();
  if(setupMode==1){ renderSetBatt(); return; }
  if(setupMode==2){ renderSaver();   return; }
  if(setupMode==3){ renderSetWifi(); return; }
  // --- SETUP 1/4: ORA ---
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_ACCENT,COL_BG);
  canvas.drawString("ORA", W/2, BAR_H+8);
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(TFT_WHITE,COL_BG);
  canvas.drawString(clockStr().c_str(), W/2, BAR_H+32);
  canvas.setTextDatum(top_left);
  drawBtn(setHm); drawBtn(setHp); drawBtn(setMm); drawBtn(setMp);
  drawBtnC(setNtp, ntpBusy ? TFT_GREEN : setNtp.col);   // si schiarisce al tocco di SYNC
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(TFT_CYAN,COL_BG);
  canvas.setCursor(6,152); canvas.print(ntpState);
  canvas.setTextColor(COL_MUTED,COL_BG); canvas.setTextDatum(middle_center);
  canvas.drawString("KEY2 = batteria", W/2, H-14);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}

void renderTorch(){
  uint16_t fill = TORCH_SHADE[torchLevel];
  canvas.fillSprite(fill);
  // testo leggibile: scuro sui toni chiari, chiaro sui toni scuri
  uint16_t txt = (torchLevel>=2) ? TFT_BLACK : TFT_WHITE;
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  canvas.setTextColor(txt,fill); canvas.drawString("TORCIA", W/2, H/2-12);
  canvas.setTextFont(&fonts::Font4); canvas.drawString(TORCH_LBL[torchLevel], W/2, H/2+14);
  canvas.setTextFont(&fonts::Font0); canvas.drawString("KEY2 = intensita", W/2, H-16);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
void renderCrono(){
  canvas.fillSprite(COL_BG); statusBar();
  uint32_t e = cronoAcc + (cronoRun ? millis()-cronoStart : 0);
  uint32_t m=e/60000, s=(e/1000)%60, t=(e/100)%10;
  char b[16]; sprintf(b,"%02lu:%02lu.%lu",(unsigned long)m,(unsigned long)s,(unsigned long)t);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(cronoRun?TFT_GREEN:TFT_WHITE,COL_BG);
  canvas.drawString(b, W/2, BAR_H+60);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED,COL_BG);
  canvas.drawString(cronoRun?"KEY2 = pausa":"KEY2 = avvia", W/2, H-44);
  canvas.drawString("tocca = azzera", W/2, H-28);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
void gameSpawnTarget(){ tgtX = 12 + random(W-24); tgtY = BAR_H+12 + random(H-BAR_H-30); }
void gameReset(){ randomSeed(micros()); ballX=W/2; ballY=H/2; ballVX=ballVY=0; gScore=0; gameSpawnTarget(); gInit=true; }
void renderGame(){
  if(!gInit) gameReset();
  // inclinazione -> accelerazione della biglia (BMI270)
  float ax=0,ay=0,az=0; M5.Imu.update(); M5.Imu.getAccelData(&ax,&ay,&az);
  ballVX += ay*1.4f; ballVY += ax*1.4f;
  ballVX *= 0.90f;  ballVY *= 0.90f;        // attrito
  ballX  += ballVX; ballY  += ballVY;
  // rimbalzo sui bordi (area di gioco sotto la barra, sopra il punteggio)
  const int r=5, top=BAR_H+2, bot=H-16, lft=2, rgt=W-2;
  if(ballX<lft+r){ ballX=lft+r; ballVX=-ballVX*0.5f; }
  if(ballX>rgt-r){ ballX=rgt-r; ballVX=-ballVX*0.5f; }
  if(ballY<top+r){ ballY=top+r; ballVY=-ballVY*0.5f; }
  if(ballY>bot-r){ ballY=bot-r; ballVY=-ballVY*0.5f; }
  // bersaglio raggiunto
  float dx=ballX-tgtX, dy=ballY-tgtY;
  if(dx*dx+dy*dy < (r+6)*(r+6)){ gScore++; M5.Speaker.tone(2400,40); gameSpawnTarget(); }
  // disegno
  canvas.fillSprite(COL_BG); statusBar();
  canvas.fillCircle(tgtX,tgtY,6,TFT_YELLOW); canvas.drawCircle(tgtX,tgtY,6,TFT_WHITE);
  canvas.fillCircle((int)ballX,(int)ballY,r,TFT_CYAN); canvas.drawCircle((int)ballX,(int)ballY,r,TFT_WHITE);
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center); canvas.setTextColor(TFT_WHITE,COL_BG);
  char b[32]; sprintf(b,"Punti: %d   KEY2=reset", gScore); canvas.drawString(b, W/2, H-8);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
void renderMouse(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  bool conn = mouseInited && bleConnected;
  canvas.setTextColor(conn?TFT_GREEN:TFT_ORANGE, COL_BG);
  canvas.drawString(conn?"BLE: connesso":"BLE: in attesa...", W/2, BAR_H+16);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString(conn?"":"accoppia da Windows", W/2, BAR_H+32);

  // pallino centrale (vero joystick): direzione = verso il bordo, distanza =
  // velocita'; torna SEMPRE al centro appena il polso torna alla posa calibrata.
  int cx=W/2, cy=BAR_H+110, R=56;
  canvas.drawCircle(cx,cy,R,TFT_DARKGREY);
  canvas.drawLine(cx-R,cy,cx+R,cy,0x3186);
  canvas.drawLine(cx,cy-R,cx,cy+R,0x3186);
  int px = cx + (int)constrain(sAX/MOUSE_MAXTILT*R, -R, R);
  int py = cy - (int)constrain(sAY/MOUSE_MAXTILT*R, -R, R);
  float dd = sqrtf(sAX*sAX+sAY*sAY);
  uint16_t bc = mouseHold?TFT_RED:(dd<MOUSE_DEAD?TFT_DARKGREY:TFT_CYAN);
  canvas.fillCircle(px,py,9,bc);
  canvas.drawCircle(px,py,9,TFT_WHITE);

  canvas.setTextColor(mouseHold?TFT_RED:COL_MUTED, COL_BG);
  canvas.drawString(mouseHold?"BLOCCATO (tocca per riprendere)":"tocca = blocca puntatore", W/2, H-40);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("KEY2 = click sinistro", W/2, H-14);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
// ---- pagina GPS: 5 viste (KEY2), vedi GV_* ----
uint32_t gpsArmAt = 0;   // doppio tocco: primo tocco "arma", il secondo entro 2 s conferma

uint16_t snrColor(int snr){
  if (snr < 0)  return COL_LINE;
  if (snr < 20) return TFT_RED;
  if (snr < 30) return TFT_ORANGE;
  if (snr < 40) return TFT_YELLOW;
  return TFT_GREEN;
}
void gpsRow(int y, const char* label, const char* value, uint16_t col){
  canvas.setTextDatum(top_left);  canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString(label, 8, y);
  canvas.setTextDatum(top_right); canvas.setTextColor(col, COL_BG);       canvas.drawString(value, W-8, y);
  canvas.setTextDatum(top_left);
}
void gpsRow(int y, const char* label, const char* value){ gpsRow(y, label, value, TFT_WHITE); }
// freccia piena che parte dal centro (cx,cy) e punta verso l'angolo deg (0 = su, orario)
void drawArrow(int cx, int cy, float deg, int len, uint16_t col){
  float a = deg * DEG_TO_RAD;
  float tx = cx + len * sinf(a), ty = cy - len * cosf(a);
  float bx = cx - len * 0.45f * sinf(a), by = cy + len * 0.45f * cosf(a);
  float lx = cx + len * 0.42f * sinf(a - 2.4f), ly = cy - len * 0.42f * cosf(a - 2.4f);
  float rx = cx + len * 0.42f * sinf(a + 2.4f), ry = cy - len * 0.42f * cosf(a + 2.4f);
  canvas.fillTriangle(tx, ty, lx, ly, cx, cy, col);
  canvas.fillTriangle(tx, ty, rx, ry, cx, cy, col);
  canvas.drawWideLine(cx, cy, bx, by, 3, col);
}

void renderGpsStat(int y0){
  bool conn = gpsModuleConnected();
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(conn?TFT_GREEN:TFT_RED, COL_BG);
  canvas.drawString(conn?"modulo collegato":"modulo: nessun dato", W/2, y0+4);
  int fx = gpsFixType();
  const char* fixLbl = (fx==3)?"FIX 3D":(fx==2)?"FIX 2D":(conn?"in ricerca...":"---");
  uint16_t fixCol = (fx==3)?TFT_GREEN:(fx==2)?TFT_ORANGE:COL_MUTED;
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(fixCol, COL_BG);
  canvas.drawString(fixLbl, W/2, y0+30);
  canvas.setTextFont(&fonts::Font0);
  char b[24]; int y = y0+56;
  satPrune();
  snprintf(b, sizeof(b), "%d / %d", satUsedCount(), gSatN);               gpsRow(y, "Sat usati/visti", b); y += 15;
  snprintf(b, sizeof(b), "%s", gps.hdop.isValid()?String(gps.hdop.hdop(),1).c_str():"---");
  float hd = gps.hdop.isValid() ? gps.hdop.hdop() : 99;
  gpsRow(y, "HDOP", b, hd < 2 ? TFT_GREEN : hd < 5 ? TFT_YELLOW : TFT_ORANGE); y += 15;
  float pd=gpsPdop(), vd=gpsVdop();
  snprintf(b, sizeof(b), "%s", pd>=0?String(pd,1).c_str():"---");          gpsRow(y, "PDOP", b); y += 15;
  snprintf(b, sizeof(b), "%s", vd>=0?String(vd,1).c_str():"---");          gpsRow(y, "VDOP", b); y += 15;
  // quanti satelliti per costellazione
  int cnt[5] = {0,0,0,0,0}; for (int i = 0; i < gSatN; i++) cnt[gSats[i].sys]++;
  for (int s = 0; s < 5; s++) if (cnt[s]){ snprintf(b, sizeof(b), "%d", cnt[s]); gpsRow(y, SYS_NAME[s], b, SYS_COL[s]); y += 15; if (y > H-50) break; }
  if (y < H-50){
    snprintf(b, sizeof(b), "%lu/%lu", (unsigned long)gps.passedChecksum(), (unsigned long)gps.failedChecksum());
    gpsRow(y, "Frasi ok/err", b, COL_MUTED);
  }
}

void renderGpsSky(int y0){
  satPrune();
  const int R = 50, cx = W/2, cy = y0 + R + 8;
  canvas.drawCircle(cx, cy, R, COL_LINE);
  canvas.drawCircle(cx, cy, R*2/3, COL_LINE);   // 30 gradi di elevazione
  canvas.drawCircle(cx, cy, R/3, COL_LINE);     // 60 gradi
  canvas.drawFastHLine(cx-R, cy, 2*R, COL_LINE);
  canvas.drawFastVLine(cx, cy-R, 2*R, COL_LINE);
  canvas.setTextDatum(middle_center); canvas.setTextColor(COL_ACCENT, COL_BG);
  canvas.drawString("N", cx, cy-R-1);
  for (int i = 0; i < gSatN; i++){
    GSat& s = gSats[i];
    if (s.el < 0 || s.az < 0) continue;
    float r = R * (90 - constrain((int)s.el, 0, 90)) / 90.0f, a = s.az * DEG_TO_RAD;
    int x = cx + r * sinf(a), y = cy - r * cosf(a);
    uint16_t c = snrColor(s.snr);
    if (satUsed(s.prn)) canvas.fillCircle(x, y, 4, c); else canvas.drawCircle(x, y, 4, c);
  }
  char b[28]; snprintf(b, sizeof(b), "in uso %d  -  visti %d", satUsedCount(), gSatN);
  canvas.setTextColor(TFT_WHITE, COL_BG); canvas.drawString(b, W/2, cy+R+10);
  // barre del segnale, dal piu' forte
  int idx[MAX_SATS]; for (int i = 0; i < gSatN; i++) idx[i] = i;
  for (int i = 0; i < gSatN; i++) for (int j = i+1; j < gSatN; j++) if (gSats[idx[j]].snr > gSats[idx[i]].snr){ int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
  const int NB = 12, bw = (W - 8) / NB, by = H - 34, bh = by - (cy + R + 20);
  for (int k = 0; k < NB && k < gSatN; k++){
    GSat& s = gSats[idx[k]];
    int h = s.snr > 0 ? constrain(s.snr, 0, 50) * bh / 50 : 2;
    int x = 4 + k * bw;
    if (satUsed(s.prn)) canvas.fillRect(x, by - h, bw - 2, h, snrColor(s.snr));
    else canvas.drawRect(x, by - h, bw - 2, h, snrColor(s.snr));
  }
  canvas.drawFastHLine(4, by, W - 8, COL_LINE);
}

void renderGpsPos(int y0){
  canvas.setTextDatum(top_left); canvas.setTextColor(TFT_WHITE,COL_BG);
  char b[24]; int y = y0;
  if (gps.location.isValid()){
    canvas.setTextFont(&fonts::Font2);
    canvas.setCursor(6,y); canvas.printf("%.6f", gps.location.lat()); y+=17;
    canvas.setCursor(6,y); canvas.printf("%.6f", gps.location.lng()); y+=20;
    canvas.setTextFont(&fonts::Font0);
  } else { canvas.setCursor(6,y+6); canvas.setTextColor(COL_MUTED,COL_BG); canvas.print("posizione: nessun fix"); y+=37; }
  snprintf(b,sizeof(b),"%s m",   gps.altitude.isValid()?String(gps.altitude.meters(),0).c_str():"---"); gpsRow(y,"Altitudine",b); y+=15;
  snprintf(b,sizeof(b),"%s km/h",gps.speed.isValid()?String(gps.speed.kmph(),1).c_str():"---");      gpsRow(y,"Velocita'",b); y+=15;
  if (gps.course.isValid()) snprintf(b,sizeof(b),"%.0f %s", gps.course.deg(), TinyGPSPlus::cardinal(gps.course.deg()));
  else strcpy(b,"---");
  gpsRow(y,"Rotta",b); y+=15;
  if (gps.date.isValid()) snprintf(b,sizeof(b),"%02d/%02d/%04d", gps.date.day(), gps.date.month(), gps.date.year()); else strcpy(b,"---");
  gpsRow(y,"Data",b); y+=15;
  if (gps.time.isValid()) snprintf(b,sizeof(b),"%02d:%02d:%02d", gps.time.hour(), gps.time.minute(), gps.time.second()); else strcpy(b,"---");
  gpsRow(y,"Ora UTC",b); y+=15;
  if (gps.location.isValid()) snprintf(b,sizeof(b),"%lu s", (unsigned long)(gps.location.age()/1000)); else strcpy(b,"---");
  gpsRow(y,"Eta' fix",b);
}

void renderGpsTrip(int y0){
  float kmh = (gps.speed.isValid() && gps.speed.age() < 3000) ? gps.speed.kmph() : 0;
  if (kmh < 1.5f) kmh = 0;   // da fermo il GPS segna 0.x km/h
  // velocita' grande: Font7 (cifre a 7 segmenti, 32x48) ingrandito il piu' possibile
  // dentro i 135 px di larghezza: 1-2 cifre x1.8 (~86 px di altezza), 3 cifre x1.3
  int v = (int)roundf(kmh);
  float sc = v >= 100 ? 1.3f : 1.8f;
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font7); canvas.setTextSize(sc);
  canvas.setTextColor(gps.location.isValid()?TFT_WHITE:COL_LINE, COL_BG);
  canvas.drawString(String(v), W/2, y0 + 46);
  canvas.setTextSize(1);
  canvas.setTextFont(&fonts::Font2); canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("km/h", W/2, y0 + 98);
  canvas.setTextFont(&fonts::Font0);
  char b[24];
  if (gps.course.isValid() && kmh > 3) snprintf(b, sizeof(b), "verso %s  %.0f", TinyGPSPlus::cardinal(gps.course.deg()), gps.course.deg());
  else strcpy(b, "fermo");
  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(b, W/2, y0 + 114);
  int y = y0 + 126;
  snprintf(b, sizeof(b), tripKm < 10 ? "%.2f km" : "%.1f km", tripKm);   gpsRow(y, "Distanza", b); y += 13;
  float avg = tripMoveMs > 10000 ? tripKm / (tripMoveMs / 3600000.0) : 0;
  snprintf(b, sizeof(b), "%.0f / %.0f", tripMaxKmh, avg);              gpsRow(y, "Max / media", b); y += 13;
  uint32_t s = tripMoveMs / 1000;
  snprintf(b, sizeof(b), "%lu:%02lu:%02lu", (unsigned long)(s/3600), (unsigned long)(s/60%60), (unsigned long)(s%60));
  gpsRow(y, "In movimento", b);
}

void renderGpsHome(int y0){
  canvas.setTextDatum(middle_center);
  if (!wptOk){
    canvas.setTextColor(TFT_WHITE, COL_BG);  canvas.drawString("Nessun punto salvato", W/2, y0+30);
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("Tocca 2 volte per", W/2, y0+56);
    canvas.drawString("salvare dove sei", W/2, y0+70);
    canvas.drawString("(es. l'auto) e poi", W/2, y0+84);
    canvas.drawString("tornarci con freccia", W/2, y0+98);
    return;
  }
  if (!gps.location.isValid()){
    canvas.setTextColor(TFT_WHITE, COL_BG);  canvas.drawString("Punto salvato", W/2, y0+30);
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString(String(wptLat, 5), W/2, y0+50);
    canvas.drawString(String(wptLon, 5), W/2, y0+64);
    canvas.setTextColor(TFT_ORANGE, COL_BG); canvas.drawString("in attesa del fix...", W/2, y0+90);
    return;
  }
  double la = gps.location.lat(), lo = gps.location.lng();
  double dist = TinyGPSPlus::distanceBetween(la, lo, wptLat, wptLon);
  double brg  = TinyGPSPlus::courseTo(la, lo, wptLat, wptLon);
  bool moving = gps.speed.isValid() && gps.speed.kmph() > 3 && gps.course.isValid();
  float ang = moving ? brg - gps.course.deg() : brg;   // in movimento: rispetto alla direzione di marcia
  const int cx = W/2, cy = y0 + 52, R = 46;
  canvas.drawCircle(cx, cy, R, COL_LINE);
  if (!moving){ canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString("N", cx, cy-R-1); }
  else canvas.fillTriangle(cx, cy-R-4, cx-4, cy-R+3, cx+4, cy-R+3, COL_ACCENT);   // "avanti"
  if (dist < 15){
    canvas.fillCircle(cx, cy, 14, TFT_GREEN);
  } else drawArrow(cx, cy, ang, R - 6, TFT_GREEN);
  char b[24];
  if (dist < 1000) snprintf(b, sizeof(b), "%.0f m", dist);
  else snprintf(b, sizeof(b), dist < 10000 ? "%.2f km" : "%.1f km", dist / 1000.0);
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(dist < 15 ? TFT_GREEN : TFT_WHITE, COL_BG);
  canvas.drawString(dist < 15 ? "Arrivato!" : b, W/2, cy + R + 18);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG);
  snprintf(b, sizeof(b), "direzione %s %.0f", TinyGPSPlus::cardinal(brg), brg);
  canvas.drawString(b, W/2, cy + R + 38);
  canvas.drawString(moving ? "rispetto a dove vai" : "fermo: N verso nord", W/2, cy + R + 50);
}

void renderGps(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  canvas.setTextColor(COL_ACCENT, COL_BG);
  char t[28]; snprintf(t, sizeof(t), "%s  %d/%d", GPS_VIEW_NAME[gpsView], gpsView + 1, GPS_VIEWS);
  canvas.drawString(t, W/2, BAR_H + 8);
  int y0 = BAR_H + 20;
  switch (gpsView){
    case GV_STAT: renderGpsStat(y0); break;
    case GV_SKY:  renderGpsSky(y0);  break;
    case GV_POS:  renderGpsPos(y0);  break;
    case GV_TRIP: renderGpsTrip(y0); break;
    case GV_HOME: renderGpsHome(y0); break;
  }
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  if (gpsArmAt && millis() - gpsArmAt > 2000){ gpsArmAt = 0; gpsSyncState = ""; }
  if (gpsSyncState[0]){
    canvas.setTextColor(gpsArmAt ? TFT_YELLOW : COL_ACCENT, COL_BG);
    canvas.drawString(gpsSyncState, W/2, H-26);
  }
  const char* hint = gpsView == GV_TRIP ? "2 tocchi: azzera" :
                     gpsView == GV_HOME ? (wptOk ? "2 tocchi: nuovo punto" : "2 tocchi: salva punto") :
                     gpsView == GV_SKY  ? "KEY2: vista dopo" : "tocco: ora dal GPS";
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString(hint, W/2, H-12);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}

void gpsTap(){
  if (gpsView == GV_TRIP || gpsView == GV_HOME){
    if (gpsArmAt && millis() - gpsArmAt < 2000){
      gpsArmAt = 0;
      if (gpsView == GV_TRIP){ tripReset(); gpsSyncState = "viaggio azzerato"; }
      else if (!gps.location.isValid()) gpsSyncState = "serve il fix GPS";
      else { wptSet(true, gps.location.lat(), gps.location.lng()); gpsSyncState = "punto salvato!"; M5.Speaker.tone(2600, 60); }
    } else { gpsArmAt = millis(); gpsSyncState = "tocca ancora: conferma"; }
  } else if (gpsView != GV_SKY) gpsTimeSync();
}
void renderWxNow(){
  int cx=W/2, cy=BAR_H+50, r=34;
  drawWxIcon(cx, cy, r, wxCat, millis());
  canvas.setTextFont(&fonts::Font4); canvas.setTextDatum(middle_center); canvas.setTextColor(TFT_WHITE,COL_BG);
  char tb[12]; sprintf(tb,"%.1f C", wxTemp);
  canvas.drawString(tb, W/2, BAR_H+96);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_ACCENT,COL_BG);
  canvas.drawString(wxDesc.c_str(), W/2, BAR_H+114);
  canvas.setTextDatum(top_left); canvas.setTextColor(TFT_WHITE,COL_BG);
  int y=BAR_H+130;
  canvas.setCursor(8,y); canvas.printf("Percepita : %.1f C", wxFeels); y+=15;
  canvas.setCursor(8,y); canvas.printf("Umidita'  : %.0f %%", wxHum); y+=15;
  canvas.setCursor(8,y); canvas.printf("Vento     : %.1f km/h", wxWindSpd); y+=15;
  canvas.setTextColor(COL_MUTED,COL_BG);
  canvas.setCursor(8,y); canvas.printf("agg. %lu s fa", (unsigned long)((millis()-wxUpdated)/1000));
}
void renderWxForecast(){
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center); canvas.setTextColor(COL_ACCENT,COL_BG);
  canvas.drawString("PROSSIME ORE", W/2, BAR_H+12);
  canvas.setTextDatum(top_left);
  if (wxFcCount==0){
    canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED,COL_BG);
    canvas.drawString("nessun dato", W/2, BAR_H+70);
    canvas.setTextDatum(top_left);
    return;
  }
  int rowH = (H-BAR_H-40) / wxFcCount;
  for (int i=0;i<wxFcCount;i++){
    int y = BAR_H+24 + i*rowH;
    time_t t=(time_t)wxFcTime[i]; struct tm* ti=localtime(&t);
    char hb[8]; sprintf(hb,"%02d:00", ti?ti->tm_hour:0);
    canvas.fillRoundRect(2,y,W-4,rowH-2,3,COL_PANEL);
    canvas.setTextColor(TFT_WHITE,COL_PANEL); canvas.setTextDatum(middle_left);
    canvas.drawString(hb, 8, y+rowH/2);
    drawWxIcon(W/2, y+rowH/2, 14, wxFcCat[i], millis()+i*400);
    canvas.setTextDatum(middle_right); canvas.setTextColor(TFT_WHITE,COL_PANEL);
    char tb[8]; sprintf(tb,"%.0f C", wxFcTemp[i]);
    canvas.drawString(tb, W-8, y+rowH/2);
    canvas.setTextDatum(top_left);
  }
}
void renderWeather(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  bool haveFix = gps.location.isValid();
  canvas.setTextColor((haveFix||gLocValid)?TFT_GREEN:TFT_ORANGE, COL_BG);
  canvas.drawString(haveFix?"GPS: fix ok":(gLocValid?"posizione: app":"GPS: in attesa..."), W/2, BAR_H+8);
  canvas.setTextDatum(top_left);

  if (wxHaveData){
    if (wxView==0) renderWxNow(); else renderWxForecast();
  } else {
    canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED,COL_BG);
    canvas.drawString("nessun dato ancora", W/2, BAR_H+90);
    canvas.setTextDatum(top_left);
  }

  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  canvas.setTextColor(wxBusy?TFT_ORANGE:COL_MUTED, COL_BG);
  canvas.drawString(wxState.c_str(), W/2, H-28);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("tocco=vista  KEY2=aggiorna", W/2, H-14);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}
void renderBarOnly(){ statusBar(); canvas.pushSprite(0,0); }
void render(){
  switch(page){
    case PG_COMP:    renderCompanion(); break;
    case PG_DRAW:    renderDraw();    break;
    case PG_LEVEL:   renderLevel();   break;
    case PG_WIFI:    renderWifi();    break;
    case PG_LORA:    renderLora();    break;
    case PG_IR:      renderIr();      break;
    case PG_TORCH:   renderTorch();   break;
    case PG_CRONO:   renderCrono();   break;
    case PG_GAME:    renderGame();    break;
    case PG_MOUSE:   renderMouse();   break;
    case PG_GPS:     renderGps();     break;
    case PG_WEATHER: renderWeather(); break;
    case PG_SETUP:   renderSetup();   break;
  }
}


void sleepScreen(){           // backlight OFF (E1.P2 e' on/off, non dimmerabile)
  if(!screenOn) return;
  M5.Display.setBrightness(0); M5.Display.sleep(); setLed(false);
  screenOn=false;
}
void wakeScreen(){            // backlight ON
  if(screenOn) return;
  M5.Display.wakeup(); M5.Display.setBrightness(255);
  screenOn=true; lastActivity=millis(); touchPrev=true;   // il tocco di risveglio non vale come tap
  render();
}
void onEnter(){
  if(page==PG_DRAW){ canvas.fillSprite(TFT_BLACK); lastDX=lastDY=-1; }
  // LoRa: ricevo SOLO sulla pagina LORA; altrove il radio va in standby
  // (niente transitori RF in background che falsavano i pulsanti).
  if(page==PG_LORA){ if(!loraReady) loraInit(); else if(loraOk) radio.startReceive(); }
  else if(loraReady && loraOk && !loraBg()) radio.standby();   // fuori pagina: ascolto solo se l'app lo chiede
  if(page==PG_IR)    irInit();
  if(page!=PG_WIFI && wifiN!=-1) wifiRadioOff();   // uscendo dalla pagina WIFI spengo la radio
  if(page==PG_WIFI && wifiN!=-1 && (wifiN==-2 || millis()-wifiScanAt>60000)) wifiScanStart();   // lista vecchia: ricerco
  if(page==PG_SETUP) setupMode=0;
  if(page==PG_GAME)  gameReset();
  if(page==PG_MOUSE){ mouseInit(); mouseCalibrate(); mouseHold=false; }
  if(page==PG_GPS)     { gpsInit(); gpsSyncState=""; gpsArmAt=0; }   // la vista resta quella di prima
  if(page==PG_WEATHER) { gpsInit(); }   // serve il GPS anche qui per la posizione
  autoRotate(true);   // COMPANION in orizzontale, il resto in verticale; si gira col dispositivo
  M5.Display.setBrightness(255);   // backlight sempre acceso (no PWM su questo HW)
  render();
}
void key2Action(){
  switch(page){
    case PG_DRAW:  canvas.fillRect(0,BAR_H,W,H-BAR_H-PAL_H,TFT_BLACK); break;
    case PG_LEVEL: levelMode ^= 1; break;
    case PG_WIFI:  wifiKey2(); break;
    case PG_LORA:  loraKey2(); break;
    case PG_IR:    irMode ^= 1; break;   // commuta tra SPEGNI e ACCENDI (invio col tocco)
    case PG_TORCH: torchLevel=(torchLevel+1)%TORCH_N; break;
    case PG_CRONO: if(cronoRun){ cronoAcc+=millis()-cronoStart; cronoRun=false; } else { cronoStart=millis(); cronoRun=true; } break;
    case PG_GAME:  gameReset(); break;
    case PG_MOUSE: mouseClick(); break;
    case PG_GPS:     gpsView=(gpsView+1)%GPS_VIEWS; gpsArmAt=0; gpsSyncState=""; break;
    case PG_WEATHER: weatherFetch(); break;
    case PG_SETUP:
      setupMode=(setupMode+1)%NUM_SETUP;
      if(setupMode==3) wifiCfgInit();   // avvia il servizio BLE solo quando serve davvero
      break;
    default: break;
  }
  render();
}
void handleTap(int x,int y){
  if(page==PG_DRAW){
    if(y>=H-PAL_H){ int sw=W/NPEN; int i=x/sw; if(i>=0&&i<NPEN) penIdx=i; render(); }
    return;
  }
  if(page==PG_WIFI){ wifiTap(x,y); render(); return; }
  if(page==PG_LEVEL){
    if(levelMode==1){
      if(!angTared){ angOffset=lastAng; angTared=true; }
      else { angTared=false; angOffset=0; }
      render();
    }
    return;
  }
  if(page==PG_LORA){ loraTap(x,y); render(); return; }
  if(page==PG_IR){
    if((x-IR_CX)*(x-IR_CX)+(y-IR_CY)*(y-IR_CY) < IR_CR*IR_CR){
      irState = irMode ? "accensione..." : "spegnimento..."; render();
      if(irMode) irTvOn(); else irTvOff();
      irState="codici inviati"; irMsg=millis();
    }
    render(); return;
  }
  if(page==PG_CRONO){ cronoAcc=0; if(cronoRun) cronoStart=millis(); render(); return; }
  if(page==PG_MOUSE){
    mouseHold = !mouseHold;
    if(!mouseHold) mouseCalibrate();   // ricalibra il centro quando si riprende
    render(); return;
  }
  if(page==PG_GPS){ gpsTap(); render(); return; }
  if(page==PG_WEATHER){ wxView=(wxView+1)%2; render(); return; }
  if(page==PG_SETUP){
    if(setupMode==0){               // ORA
      if(hit(setHm,x,y)) shiftTime(-3600);
      else if(hit(setHp,x,y)) shiftTime(3600);
      else if(hit(setMm,x,y)) shiftTime(-60);
      else if(hit(setMp,x,y)) shiftTime(60);
      else if(hit(setNtp,x,y)) ntpSyncUI();
    } else if(setupMode==2){        // RISPARMIO
      if(hit(scrMinus,x,y)) scrIdx=(scrIdx+NUM_SCR-1)%NUM_SCR;
      else if(hit(scrPlus,x,y)) scrIdx=(scrIdx+1)%NUM_SCR;
    } else if(setupMode==3){        // WIFI: tocco = dimentica la rete salvata
      wifiCredsForget();
    }                               // setupMode 1 (BATTERIA) = sola lettura
    render(); return;
  }
}

// ================= APP ANDROID "Nesso N1" (servizio BLE di controllo) ==========
// Un secondo servizio GATT accanto a quello di config WiFi, per l'app Android:
//   CMD (write)          righe di testo, campi separati da TAB:  comando\targ1\targ2...
//   STATO (read/notify)  JSON compatto con batteria, pagina, rete, versione... (ogni 3 s)
//   EVENTI (notify)      risposte ai comandi, una riga per notifica (es. le reti trovate)
// Comandi:
//   status | time\t<epoch> | wifi\t<ssid>\t<pass> | forget | scan | test | ntp
//   owm\t<chiave> | loc\t<lat>\t<lon> | wx | wxset\t<temp>\t<perc>\t<um>\t<press>\t<vento>\t<cat>\t<descr>
//   wxfc\t<n>\t(<epoch>\t<temp>\t<cat>)xN | page\t<n> | scr\t<0-5> | ir\ton|off
//   find | wake | rot\tl|p\t1|-1 | comp\t<riga del protocollo companion> | phone
// La callback BLE gira nel task di NimBLE: mette solo la riga in coda, i comandi
// (che usano WiFi, schermo, IR...) li esegue loop() con appCtlPoll().
#define APPCTL_SVC_UUID "6f6a2000-b5a3-4393-a0a9-e50e24dcca9e"
#define APPCTL_CMD_UUID "6f6a2001-b5a3-4393-a0a9-e50e24dcca9e"
#define APPCTL_STA_UUID "6f6a2002-b5a3-4393-a0a9-e50e24dcca9e"
#define APPCTL_EVT_UUID "6f6a2003-b5a3-4393-a0a9-e50e24dcca9e"
#define ACTL_LINE 200
NimBLECharacteristic *actlCmd = nullptr, *actlSta = nullptr, *actlEvt = nullptr;
QueueHandle_t actlQ = nullptr;

class AppCtlCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    std::string v = c->getValue();
    if (!actlQ || v.empty()) return;
    char buf[ACTL_LINE];
    size_t n = v.size() < ACTL_LINE - 1 ? v.size() : ACTL_LINE - 1;
    memcpy(buf, v.data(), n); buf[n] = 0;
    xQueueSend(actlQ, buf, 0);   // coda piena: il comando si perde, l'app riprova
  }
};
void appCtlInit(){
  bleStackInit();
  actlQ = xQueueCreate(12, ACTL_LINE);
  NimBLEService* svc = gBleServer->createService(APPCTL_SVC_UUID);
  actlCmd = svc->createCharacteristic(APPCTL_CMD_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  actlSta = svc->createCharacteristic(APPCTL_STA_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  actlEvt = svc->createCharacteristic(APPCTL_EVT_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  static AppCtlCB cb;
  actlCmd->setCallbacks(&cb);
  actlSta->setValue(std::string("{}"));
  actlEvt->setValue(std::string(""));
  // timeout schermo scelto dall'app (salvato)
  cfgPrefs.begin("cfg", true); scrIdx = constrain(cfgPrefs.getInt("scr", scrIdx), 0, NUM_SCR - 1); cfgPrefs.end();
}

void appEvt(const String& s){
  if (!actlEvt) return;
  actlEvt->setValue(std::string(s.c_str()));
  if (bleConnected) actlEvt->notify();
  delay(8);   // lascia respirare lo stack quando arrivano tante righe di fila (scansione)
}
String jsonEsc(const String& s){
  String o; o.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++){
    char c = s[i];
    if (c == '"' || c == '\\'){ o += '\\'; o += c; }
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}
void appStatusPush(){
  if (!actlSta) return;
  char b[300];
  snprintf(b, sizeof(b),
    "{\"fw\":\"%s\",\"bat\":%d,\"mv\":%d,\"chg\":%d,\"pg\":%d,\"on\":%d,\"ssid\":\"%s\",\"owm\":%d,"
    "\"loc\":%d,\"gps\":%d,\"scr\":%d,\"t\":%ld,\"pc\":%d,\"tel\":%d,\"rl\":%d,\"rp\":%d,\"wx\":%d}",
    FW_VERSION, gLevel, (int)M5.Power.getBatteryVoltage(), gChg ? 1 : 0, page, screenOn ? 1 : 0,
    jsonEsc(gWifiSsid).c_str(), gOwmKey.length() > 0 ? 1 : 0, gLocValid ? 1 : 0,
    gps.location.isValid() ? 1 : 0, scrIdx, (long)time(nullptr),
    companionPcConnected() ? 1 : 0, companionPhoneLive() ? 1 : 0,
    compRotSign('l'), compRotSign('p'), wxHaveData ? 1 : 0);
  actlSta->setValue(std::string(b));
  if (bleConnected) actlSta->notify();
}

bool appWifiConnect(uint32_t ms){
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF); delay(150);
  WiFi.mode(WIFI_STA); delay(150);
  WiFi.begin(gWifiSsid.c_str(), gWifiPass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < ms) delay(200);
  return WiFi.status() == WL_CONNECTED;
}
void appWifiScan(){
  wifiScanWait();   // se la pagina WIFI stava gia' cercando, aspetto che finisca
  WiFi.mode(WIFI_STA); WiFi.disconnect(); delay(50);
  int n = WiFi.scanNetworks();
  wifiCollect(n);
  appEvt("scan\t" + String(n));
  for (int i = 0; i < n && i < 25; i++){
    if (WiFi.SSID(i).length() == 0) continue;   // reti nascoste
    bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    appEvt("net\t" + String(WiFi.RSSI(i)) + "\t" + (open ? "0" : "1") + "\t" + WiFi.SSID(i));
  }
  appEvt("scanend");
  WiFi.scanDelete(); WiFi.mode(WIFI_OFF);
  if (page == PG_WIFI) render();
}

void appCmd(String line){
  while (line.length() && (line.endsWith("\n") || line.endsWith("\r"))) line.remove(line.length() - 1);
  String f[20]; int n = 0, from = 0;
  while (n < 20){
    int t = line.indexOf('\t', from);
    if (t < 0){ f[n++] = line.substring(from); break; }
    f[n++] = line.substring(from, t); from = t + 1;
  }
  String c = f[0];
  if (c == "status"){ /* solo stato */ }
  else if (c == "time" && n >= 2){
    long e = f[1].toInt();
    if (e > 1600000000L){ struct timeval tv; tv.tv_sec = e; tv.tv_usec = 0; settimeofday(&tv, nullptr); appEvt("ok\ttime"); }
    else appEvt("err\ttime\tora non valida");
  }
  else if (c == "wifi" && n >= 3 && f[1].length()){
    wifiCredsSave(f[1], f[2]);
    if (wcfgStatChr) wcfgStatChr->setValue(std::string("salvato: ") + f[1].c_str());
    appEvt("ok\twifi\t" + f[1]);
  }
  else if (c == "forget"){ wifiCredsForget(); appEvt("ok\tforget"); }
  else if (c == "scan"){ appWifiScan(); }
  else if (c == "test"){
    if (gWifiSsid.length() == 0){ appEvt("test\tfail\tnessuna rete salvata"); }
    else if (appWifiConnect(15000)){
      appEvt("test\tok\t" + WiFi.localIP().toString() + "\t" + String(WiFi.RSSI()));
      WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
    } else {
      int st = WiFi.status();
      appEvt("test\tfail\t" + String(st == WL_NO_SSID_AVAIL ? "rete non trovata" : st == WL_CONNECT_FAILED ? "password errata?" : "timeout"));
      WiFi.mode(WIFI_OFF);
    }
  }
  else if (c == "ntp"){ bool ok = ntpSync(); appEvt(String("ntp\t") + (ok ? "ok" : "fail") + "\t" + ntpState); }
  else if (c == "owm" && n >= 2){ f[1].trim(); cfgSaveOwm(f[1]); appEvt("ok\towm"); }
  else if (c == "loc" && n >= 3){
    double la = f[1].toDouble(), lo = f[2].toDouble();
    if (la >= -90 && la <= 90 && lo >= -180 && lo <= 180 && (la != 0 || lo != 0)){ cfgSaveLoc(la, lo); appEvt("ok\tloc"); }
    else appEvt("err\tloc\tposizione non valida");
  }
  else if (c == "wx"){
    bool ok = weatherFetch();
    appEvt(String("wx\t") + (ok ? "ok" : "fail") + "\t" + wxState);
    if (page == PG_WEATHER) render();
  }
  else if (c == "wxset" && n >= 8){   // meteo calcolato dal telefono (Open-Meteo): niente WiFi ne' chiave
    wxTemp = f[1].toFloat(); wxFeels = f[2].toFloat(); wxHum = f[3].toFloat();
    wxPress = f[4].toFloat(); wxWindSpd = f[5].toFloat();
    wxCat = constrain((int)f[6].toInt(), 0, (int)WX_OTHER); wxDesc = f[7];
    wxHaveData = true; wxUpdated = millis(); wxState = "dal telefono";
    appEvt("ok\twxset");
    if (page == PG_WEATHER) render();
  }
  else if (c == "wxfc" && n >= 2){
    int k = constrain((int)f[1].toInt(), 0, WX_FC_N);
    int got = 0;
    for (int i = 0; i < k && 2 + i * 3 + 2 < n; i++){
      wxFcTime[i] = (uint32_t)f[2 + i * 3].toInt();
      wxFcTemp[i] = f[3 + i * 3].toFloat();
      wxFcCat[i]  = constrain((int)f[4 + i * 3].toInt(), 0, (int)WX_OTHER);
      got++;
    }
    wxFcCount = got;
    appEvt("ok\twxfc");
    if (page == PG_WEATHER) render();
  }
  else if (c == "page" && n >= 2){
    int p = f[1].toInt();
    if (p >= 0 && p < PG_COUNT){ wakeScreen(); page = p; onEnter(); appEvt("ok\tpage"); }
    else appEvt("err\tpage\tpagina inesistente");
  }
  else if (c == "scr" && n >= 2){
    scrIdx = constrain((int)f[1].toInt(), 0, NUM_SCR - 1);
    cfgPrefs.begin("cfg", false); cfgPrefs.putInt("scr", scrIdx); cfgPrefs.end();
    lastActivity = millis();
    appEvt("ok\tscr");
    if (page == PG_SETUP) render();
  }
  else if (c == "ir" && n >= 2){
    irInit();
    if (f[1] == "on") irTvOn(); else irTvOff();
    appEvt("ok\tir");
  }
  else if (c == "find"){   // "dov'e' il Nesso?": suona e accende lo schermo
    wakeScreen();
    for (int i = 0; i < 4; i++){ M5.Speaker.tone(i % 2 ? 2000 : 2800, 180); setLed(true); delay(230); setLed(false); delay(70); }
    appEvt("ok\tfind");
  }
  else if (c == "wake"){ wakeScreen(); lastActivity = millis(); appEvt("ok\twake"); }
  else if (c == "rot" && n >= 3 && f[1].length()){
    compRotSet(f[1][0] == 'l' ? 'l' : 'p', f[2].toInt() < 0 ? -1 : 1);
    appEvt("ok\trot");
  }
  else if (c == "comp" && n >= 2){
    companionPhoneBeat();
    compParse(f[1]);
    if (f[1].startsWith("M ") && page == PG_COMP && !screenOn) wakeScreen();
  }
  else if (c == "phone"){ companionPhoneBeat(); }
  // --- GPS ---
  else if (c == "gps"){ gpsInit(); gpsStreamUntil = millis() + 15000; appGpsPush(); }   // l'app lo ripete finche' guarda
  else if (c == "wpt" && n >= 3){
    double la = f[1].toDouble(), lo = f[2].toDouble();
    if (la >= -90 && la <= 90 && lo >= -180 && lo <= 180 && (la != 0 || lo != 0)){ wptSet(true, la, lo); appEvt("ok\twpt"); }
    else appEvt("err\twpt\tposizione non valida");
  }
  else if (c == "wpthere"){
    if (gps.location.isValid()){ wptSet(true, gps.location.lat(), gps.location.lng()); appEvt("ok\twpt"); }
    else appEvt("err\twpt\til Nesso non ha il fix GPS");
  }
  else if (c == "wptclear"){ wptSet(false, 0, 0); appEvt("ok\twptclear"); }
  else if (c == "trip0"){ tripReset(); appEvt("ok\ttrip0"); }
  else if (c == "gpstime"){
    bool ok = gpsTimeSync();
    appEvt(String("gpstime\t") + (ok ? "ok" : "fail") + "\t" + gpsSyncState);
  }
  else if (appLoraCmd(c, f, n)) { /* LoRa */ }
  else appEvt("err\t" + c + "\tcomando sconosciuto");
  appStatusPush();
}

// posizione per l'app (scheda GPS), una riga TAB:
// gps conn fix lat lon alt kmh rotta usati visti hdop tripKm tripMax secMoto wptOk wLat wLon etaFix
void appGpsPush(){
  bool loc = gps.location.isValid();
  satPrune();
  char b[220];
  snprintf(b, sizeof(b), "gps\t%d\t%d\t%.6f\t%.6f\t%.0f\t%.1f\t%.0f\t%d\t%d\t%.1f\t%.3f\t%.0f\t%lu\t%d\t%.6f\t%.6f\t%ld",
    gpsModuleConnected() ? 1 : 0, gpsFixType(),
    loc ? gps.location.lat() : 0.0, loc ? gps.location.lng() : 0.0,
    gps.altitude.isValid() ? gps.altitude.meters() : 0.0,
    gps.speed.isValid() ? gps.speed.kmph() : 0.0,
    gps.course.isValid() ? gps.course.deg() : -1.0,
    satUsedCount(), gSatN, gps.hdop.isValid() ? gps.hdop.hdop() : 99.0,
    tripKm, tripMaxKmh, (unsigned long)(tripMoveMs / 1000),
    wptOk ? 1 : 0, wptLat, wptLon, loc ? (long)(gps.location.age() / 1000) : -1L);
  appEvt(String(b));
}

// ---- LoRa per l'app (scheda LoRa): righe TAB ----
//   lstat preset idx freq myId myLong myShort pkt msg altri crc duty% sendCh ok
//   lch   idx nome hash
//   lnode id short long rssi snr hops etaSec bat volt pos lat lon
//   lmsg  pid from nome epoch ch rssi mio ripetuto testo
uint32_t loraAppUntil = 0;
bool appLoraWatching(){ return bleConnected && (int32_t)(loraAppUntil - millis()) > 0; }
String tabClean(const char* s){ String o = s; o.replace('\t', ' '); o.replace('\n', ' '); return o; }
void appLoraPushNode(const MNode& n){
  char b[200];
  snprintf(b, sizeof(b), "lnode\t%lu\t%s\t%s\t%d\t%d\t%d\t%lu\t%d\t%.2f\t%d\t%ld\t%ld",
    (unsigned long)n.id, tabClean(n.sname).c_str(), tabClean(n.lname).c_str(), n.rssi, n.snr, n.hops,
    (unsigned long)((millis() - n.heard) / 1000), n.bat, n.volt, n.pos ? 1 : 0, (long)n.lat, (long)n.lon);
  appEvt(String(b));
}
void appLoraPushMsg(const MMsg& m){
  char b[90];
  snprintf(b, sizeof(b), "lmsg\t%lu\t%lu\t%s\t%ld\t%d\t%d\t%d\t%d\t",
    (unsigned long)m.pid, (unsigned long)m.from, tabClean(nodeName(m.from).c_str()).c_str(), (long)m.at, m.ch, m.rssi, m.mine ? 1 : 0, m.relayed ? 1 : 0);
  String t = m.text; t.replace('\t', ' '); t.replace('\n', ' ');
  appEvt(String(b) + t.substring(0, 160));   // la notifica BLE sta in ~240 byte
}
void appLoraPushStat(){
  char b[200];
  snprintf(b, sizeof(b), "lstat\t%s\t%d\t%.4f\t%lu\t%s\t%s\t%lu\t%lu\t%lu\t%lu\t%.2f\t%d\t%d",
    PRESETS[presetIdx].name, presetIdx, curFreq, (unsigned long)myNodeId, tabClean(myLong).c_str(), tabClean(myShort).c_str(),
    (unsigned long)pktTot, (unsigned long)pktMsg, (unsigned long)pktOther, (unsigned long)pktCrc, dutyPct(), sendCh, loraOk ? 1 : 0);
  appEvt(String(b));
  for (int c = 0; c < MAX_MCH; c++) if (mch[c].used){
    char h[60]; snprintf(h, sizeof(h), "lch\t%d\t%s\t%02x", c, tabClean(mch[c].name).c_str(), mch[c].hash); appEvt(String(h));
  }
}
void appLoraDump(){
  appLoraPushStat();
  for (int i = 0; i < mnodeN; i++) appLoraPushNode(mnodes[i]);
  for (int i = mmsgN - 1; i >= 0; i--) appLoraPushMsg(mmsgs[i]);   // dal piu' vecchio
  appEvt("ldone");
}
// comandi LoRa dall'app; true se il comando era suo
bool appLoraCmd(const String& c, String* f, int n){
  if (c == "lora"){   // l'app guarda la scheda LoRa: ascolto acceso per 20 s (lo ripete)
    bool first = !appLoraWatching();
    loraAppUntil = loraKeepUntil = millis() + 20000;
    if (!loraReady) loraInit(); else if (loraOk) radio.startReceive();
    if (first || (n >= 2 && f[1] == "all")) appLoraDump(); else appLoraPushStat();
    return true;
  }
  if (c == "lsend" && n >= 3){
    bool ok = meshSendText(f[1].toInt(), f[2]);
    appEvt(ok ? String("ok\tlsend") : String(String("err\tlsend\t") + loraTxErr));
    return true;
  }
  if (c == "lpreset" && n >= 2){
    int p = f[1].toInt();
    if (p >= 0 && p < NUM_PRESETS){ if (!loraReady) loraInit(); applyPreset(p); meshSavePreset(); loraResetStats(); appLoraPushStat(); }
    return true;
  }
  if (c == "lsendch" && n >= 2){
    int k = f[1].toInt(); if (k >= 0 && k < MAX_MCH && mch[k].used){ sendCh = k; meshSaveChan(k); }
    appLoraPushStat(); return true;
  }
  if (c == "lchan" && n >= 4){   // lchan slot nome pskBase64
    int k = f[1].toInt();
    if (k < 1 || k >= MAX_MCH){ appEvt("err\tlchan\tposto non valido"); return true; }
    uint8_t psk[48]; size_t pl = 0;
    String b64 = f[3]; b64.trim();
    if (b64.length() && mbedtls_base64_decode(psk, sizeof(psk), &pl, (const uint8_t*)b64.c_str(), b64.length()) != 0){ appEvt("err\tlchan\tchiave base64 non valida"); return true; }
    MChan nc; memset(&nc, 0, sizeof(nc));
    String nm = f[2]; nm.trim();
    if (nm.length() == 0 || nm.length() > 11){ appEvt("err\tlchan\tnome 1-11 caratteri"); return true; }
    strncpy(nc.name, nm.c_str(), sizeof(nc.name) - 1);
    if (!chanSetKey(nc, psk, pl)){ appEvt("err\tlchan\tchiave: 1, 16 o 32 byte"); return true; }
    nc.used = true; chanHash(nc); mch[k] = nc; meshSaveChan(k);
    appEvt("ok\tlchan"); appLoraPushStat(); return true;
  }
  if (c == "lchandel" && n >= 2){
    int k = f[1].toInt();
    if (k >= 1 && k < MAX_MCH){ mch[k].used = false; if (sendCh == k) sendCh = 0; meshSaveChan(k); }
    appLoraPushStat(); return true;
  }
  if (c == "lname" && n >= 3){
    String l = f[1], s = f[2]; l.trim(); s.trim();
    if (l.length()) strncpy(myLong, l.substring(0, 24).c_str(), 24);
    if (s.length()){ memset(myShort, 0, sizeof(myShort)); strncpy(myShort, s.substring(0, 4).c_str(), 4); }
    meshPrefs.begin("mesh", false); meshPrefs.putString("long", myLong); meshPrefs.putString("short", myShort); meshPrefs.end();
    bool ok = meshSendNodeInfo();
    appEvt(ok ? String("ok\tlname") : String(String("err\tlname\t") + loraTxErr));
    appLoraPushStat(); return true;
  }
  if (c == "lscan"){ loraScanStart(); appEvt("ok\tlscan"); return true; }
  return false;
}

void appCtlPoll(){
  if (!actlQ) return;
  char buf[ACTL_LINE];
  int budget = 4;   // poche righe per giro: i pulsanti restano reattivi
  while (budget-- > 0 && xQueueReceive(actlQ, buf, 0) == pdTRUE) appCmd(String(buf));
  static uint32_t lastSta = 0;
  if (bleConnected && millis() - lastSta > 3000){ lastSta = millis(); appStatusPush(); }
  static uint32_t lastGps = 0;
  if (bleConnected && gpsStreamUntil && (int32_t)(gpsStreamUntil - millis()) > 0 && millis() - lastGps > 1000){
    lastGps = millis(); appGpsPush();
  }
}

// ================= SETUP / LOOP ===============================
void setup(){
  auto cfg = M5.config(); cfg.serial_baudrate=115200; M5.begin(cfg);
  M5.Display.setRotation(0);              // VERTICALE 135x240
  M5.Speaker.setVolume(150);
  canvas.createSprite(W,H); canvas.setTextFont(&fonts::Font0);
  setenv("TZ", TZ_INFO, 1); tzset();
  shiftTime(0);                            // attiva clock; default poi impostabile
  { struct timeval tv; tv.tv_sec=1717243200; tv.tv_usec=0; settimeofday(&tv,nullptr); } // ~01/06/2024 12:00 UTC
  wifiCredsLoad();                         // se e' stata salvata una rete via BLE, usa quella
  cfgLoad();                               // chiave meteo e posizione salvate dall'app
  meshLoadCfg(); meshIdentity();           // Meshtastic: preset, canali, node id e nome
  rotLoad();                               // verso dell'accelerometro per la rotazione automatica
  wptLoad();                               // punto di ritorno della pagina GPS
  // BLE sempre attivo dal boot (prima partiva solo entrando in MOUSE o in
  // SETUP>WIFI, quindi il dispositivo non appariva finche' non ci navigavi):
  // cosi' e' visibile come "Nesso N1" subito all'accensione, sia per il mouse
  // HID sia per scrivere le credenziali WiFi.
  mouseInit();
  wifiCfgInit();
  appCtlInit();                            // servizio per l'app Android (prima dell'advertising)
  bleAdvertiseStart();
  Serial.println("\n=== Nesso N1 Suite (verticale) ===");
  M5.Speaker.tone(2000,90);
  lastActivity = millis();
  onEnter();
}

void loop(){
  M5.update();
  companionPollSerial();   // dati dal PC (Desktop Companion): letti sempre, su qualsiasi pagina
  appCtlPoll();            // comandi dall'app Android via BLE (anche a schermo spento)
  // batteria: leggo il fuel gauge solo ogni 2 s. L'I2C continuo ad ogni loop
  // disturbava la lettura dei pulsanti (anch'essi su I2C) -> falsi KEY1.
  static uint32_t lastBatt=0;
  if(gLevel<0 || millis()-lastBatt>2000){
    lastBatt=millis(); gLevel=M5.Power.getBatteryLevel(); gChg=((int)M5.Power.isCharging())>0;
  }

  // --- input + risparmio schermo ---
  // KEY1/KEY2 con debounce a 60 ms per ignorare i falsi tocchi da glitch I2C
  static Btn k1, k2;
  bool btnA = keyPressed(k1, M5.BtnA.isPressed(), 60);
  bool btnB = keyPressed(k2, M5.BtnB.isPressed(), 60);
  bool down = M5.Touch.getCount()>0; auto t=M5.Touch.getDetail();
  int tx=t.x, ty=t.y;
  if(btnA || btnB || down) lastActivity=millis();

  if(!screenOn){                          // schermo spento: il primo input riaccende e basta
    if(btnA || btnB || down) wakeScreen();
    if(page==PG_LORA || loraBg()) handleLoraRx();   // pagina LoRa, app che guarda o ricerca preset
    loraScanPoll();
    handleGpsRx();                        // GPS: una volta acceso, legge sempre (il viaggio continua a contare)
    return;
  }
  uint32_t scrTo = SCR_TIMEOUTS[scrIdx];
  bool compLive = page==PG_COMP && (companionPcConnected() || companionPhoneLive());   // il companion resta acceso col PC collegato
  if(scrTo>0 && page!=PG_TORCH && page!=PG_GAME && !compLive && millis()-lastActivity>scrTo){ sleepScreen(); return; }

  if(millis()-lastBlink>800){ lastBlink=millis(); ledOn=!ledOn; setLed(ledOn); }

  if(btnA){ page=(page+1)%PG_COUNT; onEnter(); }   // KEY1 scorre le pagine
  if(page==PG_COMP) companionKey(k2.state);        // COMPANION: KEY2 breve/lungo come il tasto del robot
  else if(btnB){ key2Action(); }                   // KEY2 azione della pagina

  if(down && !touchPrev) handleTap(tx,ty);
  // disegno continuo
  if(page==PG_DRAW && down && ty>=BAR_H && ty<H-PAL_H){
    if(lastDX<0){ lastDX=tx; lastDY=ty; }
    drawSeg(lastDX,lastDY,tx,ty,penCols[penIdx],penR);
    lastDX=tx; lastDY=ty; canvas.pushSprite(0,0);
  }
  if(!down) lastDX=lastDY=-1;
  touchPrev=down;

  if(page==PG_LORA || loraBg()) handleLoraRx();   // ricevo sulla pagina LoRa (o se l'app/ricerca lo chiede)
  loraScanPoll();
  { static bool bgWas = false; bool bg = loraBg();   // l'app ha smesso di guardare: radio in standby
    if (bgWas && !bg && page != PG_LORA && loraReady && loraOk) radio.standby();
    bgWas = bg; }
  handleGpsRx();   // NMEA: una volta acceso il GPS (pagina GPS o METEO) lo leggo sempre, cosi' il viaggio continua a contare

  wifiPoll();                               // scansioni WiFi asincrone (lista e misura)

  if(page==PG_IR && irMsg && millis()-irMsg>1500){ irMsg=0; irState="pronto"; }

  // air-mouse: aggiorno il movimento ad ogni giro di loop (non solo al refresh
  // schermo) cosi' il puntatore resta fluido anche col display a 120 ms.
  if(page==PG_MOUSE) mouseUpdate();

  // refresh: il gioco e il mouse girano piu' veloci (~25 fps), le altre pagine ogni 120 ms
  autoRotate(false);   // se il Nesso viene capovolto, gira lo schermo
  static uint32_t lr=0, lg=0;
  if(page==PG_COMP || page==PG_GAME || page==PG_MOUSE || (page==PG_WEATHER && wxHaveData && wxView==0)){ if(millis()-lg>40){ lg=millis(); render(); } }
  else if(millis()-lr>120){ lr=millis(); render(); }
}