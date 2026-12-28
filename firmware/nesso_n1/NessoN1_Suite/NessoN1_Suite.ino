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
 *    2) BOLLA   : KEY2 = vista: BOLLA (taratura salvata), LIVELLA A TUBO (gradi, %, mm/m),
 *                 INCLINOMETRO (zero, blocca, massimo), VIBRAZIONI (grafico e picco)
 *    3) WIFI    : KEY2 = vista: RETI (tocco = dettagli/misura), CANALI (canale consigliato),
 *                 MISURA (segnale dal vivo di una rete), CONNESSIONE (IP, ping, DNS, internet)
 *    4) LORA    : nodo Meshtastic EU_868 (default MediumFast). KEY2 = vista: CHAT (INVIA = frasi pronte),
 *                 NODI (nome, segnale, hop, batteria, distanza), RADIO (tocco = preset), RICERCA PRESET
 *    5) IR      : telecomando TV (Samsung, LG, Sony, Panasonic, Philips o power multi-marca).
 *                 KEY2 = vista: TELECOMANDO, NAVIGA, NUMERI, MARCA (salvata)
 *    6) TORCIA  : KEY2 = modo: BIANCA (tocco sopra = temperatura, sotto = intensita'), COLORE RGB
 *                 (tocco = selettore con colori pronti e slider tinta/saturazione/luminosita'), EFFETTI
 *    7) CRONO   : KEY2 = vista: CRONOMETRO (giri), TIMER (suona anche fuori pagina), POMODORO (25/5/15).
 *                 Comandi con i due pulsanti in basso
 *    8) GIOCO   : BIGLIA (inclinazione), SERPENTE (tocco), RIFLESSI (tocco). KEY2 = gioco, record salvati
 *    9) MOUSE   : mouse/tastiera BLE HID. Tocco sul titolo = vista: AIR MOUSE (sensibilita', destro, blocca),
 *                 TOUCHPAD (rotellina a destra), PRESENTAZIONE (frecce, F5, Esc, nero). KEY2 = click / avanti
 *   10) GPS     : Quectel L80-M39 su UART (header 8 pin in alto). KEY2 = vista (stato/cielo/posizione/comune/viaggio/torna al punto/registra GPX), tocco = ora dal GPS, 2 tocchi = azzera viaggio / salva punto
 *   11) METEO   : Open-Meteo (senza chiave) via WiFi con la posizione del GPS o del telefono, oppure
 *                 mandato dall'app. KEY2 = vista (ORA, PROSSIME ORE, PROSSIMI GIORNI), tocco = aggiorna
 *   12) SETUP   : KEY2 = vista: ORA (H/M, NTP), BATTERIA (grafico 4 h, autonomia), SCHERMO E SUONO
 *                 (timeout, volume, pagina all'accensione), SISTEMA (info, dimentica WiFi, riavvia)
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
#define FW_VERSION "1.10.0"   // riportata all'app Android "Nesso N1" (servizio BLE di controllo)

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
#include "esp_partition.h"    // mappa dei comuni nella partizione dati (GPS > COMUNE)
#include "ping/ping_sock.h"   // ping del router/internet (pagina WIFI > CONNESSIONE)
#include "lwip/ip_addr.h"
// air-mouse: mouse BLE HID scritto direttamente su NimBLE-Arduino. La libreria
// "ESP32 BLE Mouse" di T-vK usa lo stack Bluedroid classico (BLEHIDDevice.h di
// esp32-BLE-Arduino) che NON esiste sull'ESP32-C6 (solo NimBLE) -> non compila.
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEHIDDevice.h>
#include <NimBLECharacteristic.h>
#include <algorithm>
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
// IR: pulsanti del telecomando (pagina IR)
struct IrBtn { int x, y, w, h; int key; const char* lbl; };
// Meshtastic (pagina LORA): canali, nodi sentiti, messaggi
struct MChan { bool used; char name[13]; uint8_t key[32]; uint8_t keyLen; uint8_t hash; };
struct MNode {
  uint32_t id; char sname[5]; char lname[25];
  int16_t rssi; int8_t snr; int8_t hops; uint32_t heard;   // heard = millis()
  int8_t bat; float volt; bool pos; int32_t lat, lon; int32_t alt;
};
struct MMsg { uint32_t from, pid; time_t at; int16_t rssi; uint8_t ch; bool mine, relayed; String text; };
// il dito copre piu' dei pochi pixel del disegno: il tocco vale anche 5 px fuori dal bordo
const int HIT_PAD = 5;
bool hit(const TBtn& b, int px, int py) { return px>=b.x-HIT_PAD && px<b.x+b.w+HIT_PAD && py>=b.y-HIT_PAD && py<b.y+b.h+HIT_PAD; }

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
bool gUsb = false;   // alimentato da USB (in carica o carica completa)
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
TinyGPSCustom ggaQualP(gps, "GPGGA", 6),  ggaQualN(gps, "GNGGA", 6);   // qualita' del fix: 1 GPS, 2 DGPS/SBAS...
bool     gpsReady = false;
uint32_t gpsLastChar = 0;    // millis() dell'ultimo byte ricevuto -> "modulo collegato?"
uint32_t gpsCharCount = 0;
enum { GV_STAT, GV_SKY, GV_POS, GV_PLACE, GV_TRIP, GV_HOME, GV_REC };   // viste della pagina GPS (KEY2)
int      gpsView = GV_STAT;
const int GPS_VIEWS = 7;
uint32_t gpsStreamUntil = 0;   // fino a quando mandare la posizione all'app (comando "gps")
uint32_t gpsFeedUntil = 0;     // GPS del telefono via BLE (comando "gpsfeed", solo dall'app): l'app lo rinnova ogni 10 s
const char* GPS_VIEW_NAME[] = { "STATO", "CIELO", "POSIZIONE", "COMUNE", "VIAGGIO", "TORNA AL PUNTO", "REGISTRA" };

// ---- satelliti in vista (frasi GSV) e usati nel fix (frasi GSA) ----
// TinyGPS++ non da' l'elenco dei satelliti: leggo io le righe NMEA mentre passano
// (stesso flusso dato a gps.encode), controllo il checksum e tengo una tabellina.
#define MAX_SATS 40
struct GSat { uint8_t sys; uint8_t prn; int8_t el; int16_t az; int8_t snr; bool used; uint32_t seen; };
GSat gSats[MAX_SATS]; int gSatN = 0;
uint16_t gUsed[24]; int gUsedN = 0; uint32_t gUsedAt = 0;   // PRN usati (GSA, anche piu' frasi di fila)
char     nmeaBuf[100]; int nmeaLen = 0;
const char* SYS_NAME[] = { "GPS", "GLONASS", "Galileo", "BeiDou", "SBAS/altro" };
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
int sbasSys(int sys, int prn){ return sys == 0 && prn >= 33 && prn <= 64 ? 4 : sys; }   // PRN 33-64 su talker GP = SBAS (EGNOS: PRN reale +87)
void gsvSat(int sys, int prn, const char* el, const char* az, const char* snr){
  sys = sbasSys(sys, prn);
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
char     gpsAnt[12] = "?";           // da "$GPTXT,...,ANTENNA OK|OPEN|SHORT" (ATGM336H)
char     gpsSw[40] = "", gpsIc[40] = "";   // risposte a $PCAS06: "SW=..." firmware, "IC=..." chip/modulo
uint32_t gpsT0 = 0, gpsTtff = 0;    // avvio/riavvio del modulo e tempo al primo fix (ms, 0 = non ancora)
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
    // costellazione: campo 18 (NMEA 4.1: 1 GPS, 2 GLONASS, 3 Galileo, 4 BeiDou) o, se manca, dal talker
    int sys = nmeaSys(line);
    if (n > 18 && *f[18]){ int id = atoi(f[18]); sys = id == 1 ? 0 : id == 2 ? 1 : id == 3 ? 2 : id == 4 ? 3 : 4; }
    for (int k = 3; k <= 14 && k < n; k++){
      int prn = atoi(f[k]);
      if (prn > 0 && gUsedN < 24) gUsed[gUsedN++] = (uint16_t)(sbasSys(sys, prn) << 8 | prn);
    }
  } else if (!strncmp(type, "TXT", 3) && n > 4){
    if (!strncmp(f[4], "ANTENNA ", 8)) strlcpy(gpsAnt, f[4] + 8, sizeof(gpsAnt));
    else if (!strncmp(f[4], "SW=", 3) || !strncmp(f[4], "IC=", 3)){
      char* dst = f[4][0] == 'S' ? gpsSw : gpsIc;
      String t = f[4] + 3; for (int k = 5; k < n; k++){ t += ','; t += f[k]; }   // il testo puo' contenere virgole
      strlcpy(dst, t.c_str(), 40);
    }
  }
}
uint32_t nmeaEchoUntil = 0;   // #nmea: copia le frasi grezze sulla seriale per qualche secondo
void nmeaFeed(char c){
  if (c == '$'){ nmeaLen = 0; return; }
  if (c == '\r') return;
  if (c == '\n'){
    nmeaBuf[nmeaLen] = 0;
    if (nmeaEchoUntil && millis() < nmeaEchoUntil) Serial.printf("$%s\n", nmeaBuf);
    char* star = strchr(nmeaBuf, '*');
    if (star && nmeaLen > 3){
      uint8_t cs = 0; for (char* p = nmeaBuf; p < star; p++) cs ^= (uint8_t)*p;
      if ((uint8_t)strtol(star + 1, nullptr, 16) == cs){ *star = 0; nmeaLine(nmeaBuf); }
    }
    nmeaLen = 0; return;
  }
  if (nmeaLen < (int)sizeof(nmeaBuf) - 1) nmeaBuf[nmeaLen++] = c; else nmeaLen = 0;
}
bool satUsed(int sys, int prn){   // sys 4 = sconosciuta: basta il numero
  if (millis() - gUsedAt > 3000) return false;
  for (int i = 0; i < gUsedN; i++) if ((gUsed[i] & 0xFF) == prn && ((gUsed[i] >> 8) == sys || (gUsed[i] >> 8) == 4 || sys == 4)) return true;
  return false;
}
void satPrune(){   // via i satelliti non piu' annunciati da 8 s
  int j = 0;
  for (int i = 0; i < gSatN; i++) if (millis() - gSats[i].seen < 8000) gSats[j++] = gSats[i];
  gSatN = j;
}
int satHeardCount(){ int c = 0; for (int i = 0; i < gSatN; i++) if (gSats[i].snr > 0) c++; return c; }   // con segnale
int satUsedCount(){ int c = 0; for (int i = 0; i < gSatN; i++) if (satUsed(gSats[i].sys, gSats[i].prn)) c++; return c; }
// SNR tutti < 25-30 dB all'aperto = problema RF (antenna/cavo/IPEX)
void satSnrStats(int& snrMax, int& n30, int& nSig){
  snrMax = 0; n30 = 0; nSig = 0;
  for (int i = 0; i < gSatN; i++) if (gSats[i].snr > 0){ nSig++; snrMax = max(snrMax, (int)gSats[i].snr); if (gSats[i].snr >= 30) n30++; }
}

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

// ---- avvio rapido: ultima posizione salvata + ora -> modulo GPS ----
// Il modulo non ha la batteria tampone: a ogni accensione riparte "a freddo".
// Salvo l'ultima posizione buona in flash e all'avvio gliela mando con l'ora
// (messaggio CASIC AID-INI dei moduli AT6558/AT6668): sa gia' dove cercare.
bool   lastOk = false; double lastLat = 0, lastLon = 0, lastAlt = 0; uint32_t lastSavedAt = 0;
const char* gpsAidState = "";
void gpsLastLoad(){
  wptPrefs.begin("gps", true);
  lastOk = wptPrefs.getBool("lok", false);
  lastLat = wptPrefs.getDouble("llat", 0); lastLon = wptPrefs.getDouble("llon", 0); lastAlt = wptPrefs.getDouble("lalt", 0);
  wptPrefs.end();
}
void gpsLastSave(){   // dal loop: fix buono -> salvo ogni 10 min o dopo 1 km (poche scritture in flash)
  if (!gps.location.isValid() || gps.location.age() > 2000) return;
  if (gps.hdop.isValid() && gps.hdop.hdop() > 3.0) return;
  double la = gps.location.lat(), lo = gps.location.lng();
  bool far = !lastOk || TinyGPSPlus::distanceBetween(la, lo, lastLat, lastLon) > 1000;
  if (!far && lastSavedAt && millis() - lastSavedAt < 600000UL) return;
  if (!far && !lastSavedAt && lastOk && TinyGPSPlus::distanceBetween(la, lo, lastLat, lastLon) < 200){ lastSavedAt = millis(); return; }
  lastOk = true; lastLat = la; lastLon = lo; lastAlt = gps.altitude.isValid() ? gps.altitude.meters() : 0; lastSavedAt = millis();
  wptPrefs.begin("gps", false);
  wptPrefs.putBool("lok", true); wptPrefs.putDouble("llat", lastLat); wptPrefs.putDouble("llon", lastLon); wptPrefs.putDouble("lalt", lastAlt);
  wptPrefs.end();
}
void casicSend(uint8_t cls, uint8_t id, const uint8_t* pl, uint16_t len){
  uint8_t h[6] = { 0xBA, 0xCE, (uint8_t)(len & 0xFF), (uint8_t)(len >> 8), cls, id };
  uint32_t ck = ((uint32_t)id << 24) + ((uint32_t)cls << 16) + len;
  for (uint16_t i = 0; i + 3 < len; i += 4) ck += (uint32_t)pl[i] | ((uint32_t)pl[i+1] << 8) | ((uint32_t)pl[i+2] << 16) | ((uint32_t)pl[i+3] << 24);
  uint8_t c[4] = { (uint8_t)ck, (uint8_t)(ck >> 8), (uint8_t)(ck >> 16), (uint8_t)(ck >> 24) };
  gpsSerial.write(h, 6); gpsSerial.write(pl, len); gpsSerial.write(c, 4);
}
void gpsAid(){
  if (!gpsReady) return;
  time_t now = time(nullptr);
  bool tOk = now > 1700000000;
  if (!lastOk && !tOk){ gpsAidState = "nessun dato salvato"; return; }
  uint8_t pl[56]; memset(pl, 0, sizeof(pl));
  double la = lastLat, lo = lastLon, al = lastAlt, tow = 0; uint16_t wn = 0;
  if (tOk){ uint32_t g = (uint32_t)(now - 315964800L + 18); wn = g / 604800UL; tow = g % 604800UL; }   // GPS = UTC + 18 s
  float fb = 0, pAcc = 10000, tAcc = 3, fAcc = 0;
  memcpy(pl + 0, &la, 8); memcpy(pl + 8, &lo, 8); memcpy(pl + 16, &al, 8); memcpy(pl + 24, &tow, 8);
  memcpy(pl + 32, &fb, 4); memcpy(pl + 36, &pAcc, 4); memcpy(pl + 40, &tAcc, 4); memcpy(pl + 44, &fAcc, 4);
  memcpy(pl + 52, &wn, 2);
  pl[54] = 0;                                                     // sorgente dell'ora
  pl[55] = (lastOk ? 0x01 | 0x20 : 0) | (tOk ? 0x02 : 0);         // posizione (lat/lon) e/o ora valide
  casicSend(0x0B, 0x01, pl, sizeof(pl));
  gpsAidState = lastOk && tOk ? "avvio rapido: posizione+ora" : lastOk ? "avvio rapido: posizione" : "avvio rapido: ora";
}

uint32_t gpsAidAt = 0;   // aiuto da mandare dopo il riavvio del modulo
// l'ora arriva dopo (telefono/NTP/RTC) e non ho ancora il fix: rimando l'aiuto con l'ora
void gpsAidRetry(){
  if (gpsAidAt && millis() > gpsAidAt){ gpsAidAt = 0; gpsAid(); }
  static bool done = false;
  if (done || !gpsReady || gps.location.isValid()) return;
  if (time(nullptr) > 1700000000 && strstr(gpsAidState, "ora") == nullptr){ gpsAid(); done = true; }
}
// riavvio del modulo GPS (comando CASIC $PCAS10): 0 caldo, 1 tiepido, 2 freddo, 3 di fabbrica
// comando CASIC testuale: body senza '$' e checksum, es. "PCAS06,0"
void gpsPcas(const char* body){
  if (!gpsReady) return;
  uint8_t cs = 0; for (const char* q = body; *q; q++) cs ^= (uint8_t)*q;
  gpsSerial.printf("$%s*%02X\r\n", body, cs);
}
extern char casicLast[40];   // definita piu' sotto, con il parser CASIC
void gpsReset(int mode){
  if (!gpsReady) return;
  char b[16]; snprintf(b, sizeof(b), "PCAS10,%d", constrain(mode, 0, 3));
  gpsPcas(b);
  satPrune(); gSatN = 0; gUsedN = 0;
  gpsT0 = millis(); gpsTtff = 0;
  gpsAidAt = millis() + 1500;
  strlcpy(casicLast, "nessuna risposta", sizeof(casicLast));   // la risposta vecchia non vale per il nuovo AID
}
// Velocita' della seriale: a 9600 baud passano ~960 byte/s, ma con GPS+GLONASS+BeiDou
// e il fix le frasi GSV/GSA superano quel limite -> il modulo le accoda e i dati
// (velocita' compresa) arrivano con secondi di ritardo. Porto il modulo a 115200
// ($PCAS01,5, non salvato: a ogni accensione riparte a 9600). Se a 115200 non arriva
// niente di valido torno a 9600 (modulo che non capisce il comando).
#define GPS_BAUD_HI 115200
uint32_t gpsBaud = GPS_BAUD, gpsBaudAt = 0, gpsBaudPass = 0;
int      gpsHiTries = 0;
void gpsHiBaud(){
  if (gpsHiTries >= 3) return;
  gpsHiTries++;
  gpsSerial.updateBaudRate(GPS_BAUD);   // se il modulo e' gia' a 115200 (ESP riavviato da solo) questo e' rumore innocuo
  uint8_t cs = 0; for (const char* q = "PCAS01,5"; *q; q++) cs ^= (uint8_t)*q;
  gpsSerial.printf("$PCAS01,5*%02X\r\n", cs);
  gpsSerial.flush(); delay(20);
  gpsSerial.updateBaudRate(GPS_BAUD_HI);
  gpsBaud = GPS_BAUD_HI; gpsBaudAt = millis(); gpsBaudPass = gps.passedChecksum();
}
void gpsBaudCheck(){   // dal loop: niente frasi valide per 3 s -> provo l'altra velocita'
  if (!gpsReady) return;
  if (gps.passedChecksum() != gpsBaudPass){ gpsBaudPass = gps.passedChecksum(); gpsBaudAt = millis();
    if (gpsBaud == GPS_BAUD_HI) gpsHiTries = 0;               // 115200 funziona
    else if (gpsHiTries < 3) gpsHiBaud();   // a 9600 funziona: riprovo a salire (es. dopo un reset di fabbrica)
    return; }
  if (millis() - gpsBaudAt < 3000) return;
  gpsBaud = gpsBaud == GPS_BAUD_HI ? GPS_BAUD : GPS_BAUD_HI;
  gpsSerial.updateBaudRate(gpsBaud); gpsBaudAt = millis();
}
void gpsInit(){
  if (gpsReady) return;
  gpsSerial.setRxBufferSize(2048);   // ~2 s di NMEA: se il loop si ferma un attimo non perdo le frasi del fix
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  gpsReady = true; gpsT0 = millis();
  gpsHiBaud();
  gpsLastLoad(); delay(50); gpsAid();   // aiuto al modulo per il primo fix
  gpsPcas("PCAS04,7");                  // GPS+BeiDou+GLONASS (non salvato nel modulo: lo rimando a ogni avvio)
  gpsPcas("PCAS06,0"); gpsPcas("PCAS06,1");   // chiedo versione firmware e modello: rispondono con $GPTXT SW=/IC=
}
// risposte binarie CASIC: ACK-ACK (05 01) / ACK-NAK (05 00) con classe e id del messaggio confermato
uint8_t  csWin[8]; int csN = 0;
char     casicLast[40] = "nessuna risposta";
void casicSniff(uint8_t b){
  if (csN < 8) csWin[csN++] = b; else { memmove(csWin, csWin + 1, 7); csWin[7] = b; }
  if (csN == 8 && csWin[0] == 0xBA && csWin[1] == 0xCE && csWin[4] == 0x05)
    snprintf(casicLast, sizeof(casicLast), "%s %02X-%02X dopo %lus", csWin[5] ? "ACK" : "NAK", csWin[6], csWin[7], (unsigned long)(millis() / 1000));
}
void handleGpsRx(){
  if (!gpsReady) return;
  while (gpsSerial.available()){
    char c = gpsSerial.read();
    casicSniff((uint8_t)c);
    nmeaFeed(c);
    if (gps.encode(c) && gps.location.isUpdated()){ if (!gpsTtff) gpsTtff = max(1UL, millis() - gpsT0); tripUpdate(); trkUpdate(); }
    gpsLastChar = millis(); gpsCharCount++;
  }
  gpsBaudCheck();
}
bool gpsModuleConnected(){ return gpsReady && gpsCharCount>0 && (millis()-gpsLastChar < 3000); }
int  gpsFixType(){   // 1=nessun fix, 2=2D, 3=3D (0 = sconosciuto/non ancora ricevuto)
  if (gsaFixN.isValid()) return atoi(gsaFixN.value());
  if (gsaFixP.isValid()) return atoi(gsaFixP.value());
  return gps.location.isValid() ? 2 : 0;   // stima grezza se la frase GSA non e' ancora arrivata
}
int  gpsQual(){ if (ggaQualN.isValid()) return atoi(ggaQualN.value()); if (ggaQualP.isValid()) return atoi(ggaQualP.value()); return -1; }
const char* gpsQualName(int q){
  switch (q){ case 0: return "nessuno"; case 1: return "GPS"; case 2: return "DGPS/SBAS"; case 3: return "PPS";
    case 4: return "RTK"; case 5: return "RTK-float"; case 6: return "stimato"; default: return "?"; }
}
float gpsPdop(){ if (gsaPdopN.isValid()) return atof(gsaPdopN.value()); if (gsaPdopP.isValid()) return atof(gsaPdopP.value()); return -1; }
float gpsVdop(){ if (gsaVdopN.isValid()) return atof(gsaVdopN.value()); if (gsaVdopP.isValid()) return atof(gsaVdopP.value()); return -1; }

// sincronizza l'orologio dal GPS (utile senza WiFi/internet: l'unica alternativa
// finora era l'NTP). Il GPS da' l'ora in UTC -> per calcolare l'epoch corretto
// scambio temporaneamente il fuso a UTC puro, converto, e ripristino TZ_INFO
// (altrimenti mktime() interpreterebbe l'orario UTC come se fosse gia' locale).
const char* gpsSyncState = "";
time_t gpsEpoch(){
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
  return utcEpoch;
}
bool gpsTimeSync(){
  if (!(gps.date.isValid() && gps.time.isValid())) { gpsSyncState = "nessun dato GPS valido"; return false; }
  if (gps.date.age() > 2000 || gps.time.age() > 2000) { gpsSyncState = "dato GPS non aggiornato"; return false; }
  time_t utcEpoch = gpsEpoch();
  if (utcEpoch <= 0) { gpsSyncState = "errore conversione"; return false; }
  struct timeval tv; tv.tv_sec = utcEpoch; tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
  gpsSyncState = "ora sincronizzata!";
  return true;
}

// ---- traccia GPX (GPS > REGISTRA) ----
// I punti stanno nella partizione "ffat", 2 MB dopo l'inizio: prima c'e' la mappa dei comuni
// (~1,2 MB), che non va toccata. Scritti uno alla volta: se la batteria finisce la traccia resta.
// Posto 0 = intestazione, poi un TrkPt per posto. L'app la scarica via BLE e ne fa un file .gpx.
struct TrkPt { uint32_t t; int32_t lat, lon; int16_t alt; uint16_t zero; };   // t = epoch UTC; 1e-7 gradi; metri
static_assert(sizeof(TrkPt) == 16, "TrkPt deve dividere il settore da 4096");
const uint32_t TRK_OFF = 0x200000, TRK_SEC = 4096 / sizeof(TrkPt);
const uint32_t TRK_MAX = 0x100000 / sizeof(TrkPt) - 1;   // shortcut: una sola traccia da 65535 punti (~18 h in movimento), piu' tracce se serve
const uint32_t TRK_MAGIC = 0x314B5254;                   // "TRK1"
const esp_partition_t* trkPart = nullptr;
bool     trkOn = false;
uint32_t trkN = 0, trkT0 = 0, trkT1 = 0;   // punti salvati, ora del primo e dell'ultimo
double   trkLat = 0, trkLon = 0;

uint32_t trkTime(uint32_t slot){
  uint32_t t = 0xFFFFFFFF;
  esp_partition_read(trkPart, TRK_OFF + slot * sizeof(TrkPt), &t, sizeof(t));
  return t;
}
void trkLoad(){   // all'avvio: ritrova la traccia gia' salvata
  trkPart = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "ffat");
  if (!trkPart || trkTime(0) != TRK_MAGIC) return;
  uint32_t s = 0;   // primo posto libero: prima a settori interi, poi uno per uno
  while (s <= TRK_MAX && trkTime(s + TRK_SEC - 1) != 0xFFFFFFFF) s += TRK_SEC;
  while (s <= TRK_MAX && trkTime(s) != 0xFFFFFFFF) s++;
  trkN = s - 1;
  if (trkN){ trkT0 = trkTime(1); trkT1 = trkTime(trkN); }
}
bool trkClear(){   // senza intestazione la traccia non esiste piu': basta il primo settore
  if (!trkPart || esp_partition_erase_range(trkPart, TRK_OFF, 4096) != ESP_OK) return false;
  trkN = trkT0 = trkT1 = 0;
  return true;
}
bool trkStart(){   // cancella la traccia di prima
  TrkPt h = { TRK_MAGIC, 0, 0, 0, 0 };
  trkOn = trkClear() && esp_partition_write(trkPart, TRK_OFF, &h, sizeof(h)) == ESP_OK;
  return trkOn;
}
void trkUpdate(){   // a ogni posizione nuova: un punto ogni 5 m, o ogni 30 s da fermo
  if (!trkOn || !gps.location.isValid() || gps.location.age() > 2500) return;
  if (gps.hdop.isValid() && gps.hdop.hdop() > 5.0) return;
  if (!gps.date.isValid() || !gps.time.isValid() || gps.date.year() < 2024) return;
  uint32_t t = gpsEpoch();
  double la = gps.location.lat(), lo = gps.location.lng();
  if (trkN){
    if (t <= trkT1) return;   // stesso secondo, o mezzanotte con la data ancora vecchia
    if (t - trkT1 < 30 && TinyGPSPlus::distanceBetween(trkLat, trkLon, la, lo) < 5) return;
  }
  uint32_t slot = trkN + 1;
  TrkPt p = { t, (int32_t)lround(la * 1e7), (int32_t)lround(lo * 1e7),
              (int16_t)(gps.altitude.isValid() ? constrain(gps.altitude.meters(), -1000.0, 30000.0) : 0), 0 };
  // ultimo posto del settore: cancello PRIMA il successivo, cosi' dopo un riavvio la fine si trova sempre
  bool ok = true;
  if (slot % TRK_SEC == TRK_SEC - 1 && slot < TRK_MAX)
    ok = esp_partition_erase_range(trkPart, TRK_OFF + (slot + 1) * sizeof(TrkPt), 4096) == ESP_OK;
  ok = ok && esp_partition_write(trkPart, TRK_OFF + slot * sizeof(TrkPt), &p, sizeof(p)) == ESP_OK;
  if (!ok){ trkOn = false; gpsSyncState = "errore di memoria"; M5.Speaker.tone(600, 400); return; }
  if (!trkN) trkT0 = t;
  trkN = slot; trkT1 = t; trkLat = la; trkLon = lo;
  if (trkN >= TRK_MAX){ trkOn = false; gpsSyncState = "memoria piena"; M5.Speaker.tone(600, 400); }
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
String wxState    = "tocca = aggiorna";
bool   wxHaveData = false;
int    wxCat = WX_OTHER, wxCode = -1; bool wxIsDay = true;
float  wxTemp=0, wxFeels=0, wxHum=0, wxPress=0, wxWindSpd=0, wxWindDir=-1;
String wxDesc = "";
uint32_t wxUpdated = 0;      // millis() dell'ultimo aggiornamento
time_t   wxUpdatedAt = 0;    // ora dell'ultimo aggiornamento (per "aggiornato alle")
String   wxSource = "";      // "Nesso (WiFi)" o "telefono"
time_t   wxSunrise = 0, wxSunset = 0;
int    wxView = 0;           // 0 = ORA, 1 = PROSSIME ORE, 2 = PROSSIMI GIORNI
// prossime 12 ore
#define WX_HN 12
uint32_t wxHTime[WX_HN]; float wxHTemp[WX_HN]; int8_t wxHRain[WX_HN]; int16_t wxHCode[WX_HN]; int wxHCount = 0;
// prossimi 5 giorni
#define WX_DN 5
uint32_t wxDTime[WX_DN]; float wxDMax[WX_DN], wxDMin[WX_DN]; int8_t wxDRain[WX_DN]; int16_t wxDCode[WX_DN]; int wxDCount = 0;
uint32_t wxTriedAt = 0;      // ultimo tentativo automatico (non riprovo a raffica)
uint32_t pageEnterAt = 0;    // da quanto sono sulla pagina corrente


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

// codice meteo WMO (Open-Meteo) -> categoria dell'icona e descrizione
int wmoCat(int c){
  if (c == 0 || c == 1) return WX_CLEAR;
  if (c == 2 || c == 3) return WX_CLOUDS;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return WX_RAIN;
  if (c >= 95) return WX_STORM;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WX_SNOW;
  if (c == 45 || c == 48) return WX_FOG;
  return WX_OTHER;
}
const char* wmoDesc(int c){
  switch (c){
    case 0: return "sereno"; case 1: return "poco nuvoloso"; case 2: return "parz. nuvoloso"; case 3: return "coperto";
    case 45: case 48: return "nebbia";
    case 51: case 53: case 55: return "pioviggine"; case 56: case 57: return "pioviggine gelata";
    case 61: return "pioggia debole"; case 63: return "pioggia"; case 65: return "pioggia forte";
    case 66: case 67: return "pioggia gelata";
    case 71: case 73: case 75: case 77: return "neve";
    case 80: case 81: case 82: return "rovesci"; case 85: case 86: return "rovesci di neve";
    case 95: return "temporale"; case 96: case 99: return "temporale e grandine";
    default: return "variabile";
  }
}
int catToWmo(int cat){ const int m[] = {0, 3, 61, 95, 71, 45, 2}; return m[constrain(cat, 0, 6)]; }
const char* windDir(float d){ static const char* n[] = {"N","NE","E","SE","S","SO","O","NO"}; return d < 0 ? "" : n[((int)((d + 22.5f) / 45)) % 8]; }
bool wxLocation(double& lat, double& lon){
  if (gps.location.isValid()){ lat = gps.location.lat(); lon = gps.location.lng(); return true; }
  if (gLocValid){ lat = gLocLat; lon = gLocLon; return true; }
  return false;
}

// Open-Meteo: gratis e senza chiave. Ora + 12 ore + 5 giorni in una sola richiesta.
bool weatherFetch(){
  double lat, lon;
  if (!wxLocation(lat, lon)){ wxState = "serve GPS o il telefono"; return false; }
  if (gWifiSsid.length() == 0){ wxState = "nessuna rete WiFi"; return false; }
  wxBusy = true; wxState = "connessione WiFi..."; render();
  wifiScanWait();
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF); delay(150);
  WiFi.mode(WIFI_STA); delay(150);
  WiFi.begin(gWifiSsid.c_str(), gWifiPass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(200);
  if (WiFi.status() != WL_CONNECTED){ wxState = "WiFi non collegato"; WiFi.mode(WIFI_OFF); wxBusy = false; return false; }
  wxState = "scarico il meteo..."; render();
  bool ok = false;
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  char url[520];
  snprintf(url, sizeof(url),
    "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
    "&current=temperature_2m,apparent_temperature,relative_humidity_2m,pressure_msl,wind_speed_10m,wind_direction_10m,weather_code,is_day"
    "&hourly=temperature_2m,precipitation_probability,weather_code&forecast_hours=%d"
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset&forecast_days=%d"
    "&timezone=auto&timeformat=unixtime", lat, lon, WX_HN + 1, WX_DN);
  if (http.begin(client, url)){
    http.setTimeout(10000);
    if (http.GET() == 200){
      JsonDocument doc;
      String body = http.getString();   // piccola (~3 KB): la leggo tutta, cosi' va bene anche col chunked
      if (!deserializeJson(doc, body)){
        JsonObject cur = doc["current"];
        wxTemp = cur["temperature_2m"] | 0.0; wxFeels = cur["apparent_temperature"] | 0.0;
        wxHum = cur["relative_humidity_2m"] | 0.0; wxPress = cur["pressure_msl"] | 0.0;
        wxWindSpd = cur["wind_speed_10m"] | 0.0; wxWindDir = cur["wind_direction_10m"] | -1.0;
        wxCode = cur["weather_code"] | -1; wxIsDay = (cur["is_day"] | 1) == 1;
        wxCat = wmoCat(wxCode); wxDesc = wmoDesc(wxCode);
        JsonObject h = doc["hourly"]; JsonArray ht = h["time"];
        uint32_t now = time(nullptr); wxHCount = 0;
        for (size_t i = 0; i < ht.size() && wxHCount < WX_HN; i++){
          uint32_t tt = ht[i]; if (tt + 3600 <= now) continue;   // salto l'ora gia' passata
          wxHTime[wxHCount] = tt; wxHTemp[wxHCount] = h["temperature_2m"][i] | 0.0;
          wxHRain[wxHCount] = h["precipitation_probability"][i] | 0; wxHCode[wxHCount] = h["weather_code"][i] | 0;
          wxHCount++;
        }
        JsonObject d = doc["daily"]; JsonArray dt = d["time"]; wxDCount = 0;
        for (size_t i = 0; i < dt.size() && wxDCount < WX_DN; i++, wxDCount++){
          wxDTime[i] = dt[i]; wxDCode[i] = d["weather_code"][i] | 0;
          wxDMax[i] = d["temperature_2m_max"][i] | 0.0; wxDMin[i] = d["temperature_2m_min"][i] | 0.0;
          wxDRain[i] = d["precipitation_probability_max"][i] | 0;
        }
        wxSunrise = d["sunrise"][0] | 0; wxSunset = d["sunset"][0] | 0;
        wxHaveData = true; wxUpdated = millis(); wxUpdatedAt = time(nullptr); wxSource = "Nesso";
        ok = true;
      }
    }
    http.end();
  }
  wxState = ok ? "aggiornato" : "errore Open-Meteo";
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
float mouseSens = 500.0f;            // px/s alla massima inclinazione (sensibilita' scelta nella pagina)
uint8_t mBtns = 0;                   // tasti del mouse tenuti premuti (KEY2 = sinistro, per trascinare)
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
    float speed = norm*norm * mouseSens;
    float ux = sAX/dist, uy = sAY/dist;
    mAccX +=  ux*speed*dt;
    mAccY += -uy*speed*dt;
  }
  int mx = (int)mAccX, my = (int)mAccY;
  mAccX -= mx; mAccY -= my;
  mx = constrain(mx, -100, 100); my = constrain(my, -100, 100);
  if (mx != 0 || my != 0) mouseSend(mBtns, mx, my, 0);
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
// SETUP pagina 1 (orologio)
// SETUP pagina 3 (risparmio): selettore timeout schermo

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
// ================= PAGINA BOLLA: BOLLA / TUBO / INCLINOMETRO / VIBRAZIONI =================
// Assi dell'IMU nel Nesso in verticale: ax lungo lo schermo (alto-basso), ay di traverso.
enum { LVL_BUBBLE, LVL_TUBE, LVL_INCL, LVL_VIB };
const char* LVL_VIEW[] = { "BOLLA", "LIVELLA A TUBO", "INCLINOMETRO", "VIBRAZIONI" };
float lvlCalX = 0, lvlCalY = 0;      // taratura della bolla (salvata): accelerazione "a piano"
bool  lvlCal = false;
float tubeZero = 0;                  // zero del tubo (gradi)
bool  inclHold = false; float inclHeld = 0, inclMax = 0;
uint32_t lvlArmAt = 0;               // doppio tocco
bool  lvlWasLevel = false;           // per il bip quando va in bolla
// vibrazioni: |a| - 1 g in milli-g, ~25 campioni al secondo
#define VIB_N 100
int16_t vibHist[VIB_N]; int vibN = 0; int vibPeak = 0;
Preferences lvlPrefs;
TBtn lbZero = { 4,  H - 40, 62, 28, "ZERO", 0x2A69 };
TBtn lbHold = { 69, H - 40, 62, 28, "BLOCCA", 0x4208 };

void levelLoad(){ lvlPrefs.begin("level", true); lvlCal = lvlPrefs.getBool("cal", false); lvlCalX = lvlPrefs.getFloat("x", 0); lvlCalY = lvlPrefs.getFloat("y", 0); lvlPrefs.end(); }
void levelSaveCal(){ lvlPrefs.begin("level", false); lvlPrefs.putBool("cal", lvlCal); lvlPrefs.putFloat("x", lvlCalX); lvlPrefs.putFloat("y", lvlCalY); lvlPrefs.end(); }

void levelSample(float& ax, float& ay, float& az){
  float x = 0, y = 0, z = 0; M5.Imu.update(); M5.Imu.getAccelData(&x, &y, &z);
  // media esponenziale: liscia ma non lenta (la pagina si ridisegna a 25 fps)
  sAx = sAx * 0.80f + x * 0.20f; sAy = sAy * 0.80f + y * 0.20f; sAz = sAz * 0.80f + z * 0.20f;
  ax = sAx; ay = sAy; az = sAz;
  float m = sqrtf(x * x + y * y + z * z);   // grezzo, per le vibrazioni
  int mg = (int)fabsf((m - 1.0f) * 1000);
  if (vibN == VIB_N){ memmove(vibHist, vibHist + 1, (VIB_N - 1) * 2); vibN--; }
  vibHist[vibN++] = mg; if (mg > vibPeak) vibPeak = mg;
}
void levelBeep(bool level){ if (level && !lvlWasLevel) M5.Speaker.tone(2600, 40); lvlWasLevel = level; }
bool levelDouble(){   // true al secondo tocco entro 1,5 s
  if (lvlArmAt && millis() - lvlArmAt < 1500){ lvlArmAt = 0; return true; }
  lvlArmAt = millis(); return false;
}

void renderLvlBubble(int y0, float ax, float ay, float az){
  float cx_ = ax - (lvlCal ? lvlCalX : 0), cy_ = ay - (lvlCal ? lvlCalY : 0);
  int cx = W/2, cy = y0 + 76, R = 58;
  canvas.fillCircle(cx, cy, R + 3, 0x0841);
  canvas.drawCircle(cx, cy, R, TFT_DARKGREY);
  canvas.drawCircle(cx, cy, R * 2 / 3, 0x3186); canvas.drawCircle(cx, cy, R / 3, 0x3186);
  canvas.drawLine(cx - R, cy, cx + R, cy, 0x3186); canvas.drawLine(cx, cy - R, cx, cy + R, 0x3186);
  int bx = cx + (int)(cy_ * R * 1.6f), by = cy + (int)(cx_ * R * 1.6f);
  float d = sqrtf((float)(bx - cx) * (bx - cx) + (by - cy) * (by - cy));
  if (d > R - 11){ bx = cx + (bx - cx) * (R - 11) / d; by = cy + (by - cy) * (R - 11) / d; }   // resta dentro il cerchio
  float angX = atan2f(cx_, az) * 57.2958f, angY = atan2f(cy_, az) * 57.2958f;
  bool level = fabsf(angX) < 0.5f && fabsf(angY) < 0.5f;
  levelBeep(level);
  uint16_t bc = level ? TFT_GREEN : (d < R / 3 ? TFT_CYAN : TFT_ORANGE);
  canvas.drawCircle(cx, cy, 12, 0x528A);
  canvas.fillCircle(bx, by, 11, bc); canvas.drawCircle(bx, by, 11, TFT_WHITE);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font2); canvas.setTextColor(level ? TFT_GREEN : TFT_WHITE, COL_BG);
  canvas.drawString(level ? "IN BOLLA" : "inclina", cx, cy + R + 14);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(TFT_WHITE, COL_BG);
  char b[32]; snprintf(b, sizeof(b), "%+.1f / %+.1f gradi", angX, angY); canvas.drawString(b, cx, cy + R + 30);
  canvas.setTextColor(lvlCal ? TFT_ORANGE : COL_MUTED, COL_BG);
  canvas.drawString(lvlCal ? "tarata: 2 tocchi=togli" : "2 tocchi: tara qui", cx, H - 10);
}

void renderLvlTube(int y0, float ax, float ay, float az){
  float ang = atan2f(ax, sqrtf(ay * ay + az * az)) * 57.2958f - tubeZero;   // inclinazione lungo il Nesso
  bool level = fabsf(ang) < 0.3f; levelBeep(level);
  // tubo verticale a sinistra: 10 gradi = fondo scala
  const int tx = 10, tw = 30, ty = y0 + 4, th = H - y0 - 30, mid = ty + th / 2;
  canvas.fillRoundRect(tx, ty, tw, th, tw / 2, 0x0841); canvas.drawRoundRect(tx, ty, tw, th, tw / 2, TFT_DARKGREY);
  canvas.drawFastHLine(tx - 4, mid - 14, tw + 8, 0x6B4D); canvas.drawFastHLine(tx - 4, mid + 14, tw + 8, 0x6B4D);
  int off = (int)constrain(ang / 10.0f * (th / 2 - 16), -(th / 2 - 16), th / 2 - 16);
  canvas.fillRoundRect(tx + 4, mid + off - 12, tw - 8, 24, 10, level ? TFT_GREEN : (fabsf(ang) < 2 ? TFT_CYAN : TFT_ORANGE));
  // numeri a destra
  int nx = tx + tw + 8 + (W - tx - tw - 8) / 2;
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(level ? TFT_GREEN : TFT_WHITE, COL_BG);
  char b[24]; snprintf(b, sizeof(b), "%.1f", fabsf(ang)); canvas.drawString(b, nx, y0 + 24);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("gradi", nx, y0 + 42);
  float pct = tanf(fabsf(ang) / 57.2958f) * 100;
  canvas.setTextFont(&fonts::Font2); canvas.setTextColor(TFT_WHITE, COL_BG);
  snprintf(b, sizeof(b), "%.1f %%", pct); canvas.drawString(b, nx, y0 + 66);
  snprintf(b, sizeof(b), "%.0f mm/m", pct * 10); canvas.drawString(b, nx, y0 + 86);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("pendenza", nx, y0 + 102);
  canvas.setTextColor(level ? TFT_GREEN : TFT_YELLOW, COL_BG);
  if (level) canvas.drawString("A LIVELLO", nx, y0 + 130);
  else { canvas.drawString("alza il lato", nx, y0 + 124); canvas.drawString(off < 0 ? "in basso" : "in alto", nx, y0 + 136); }
  canvas.setTextColor(tubeZero != 0 ? TFT_ORANGE : COL_MUTED, COL_BG);
  canvas.drawString(tubeZero != 0 ? "zero spostato" : "", nx, y0 + 160);
  canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("2 tocchi: zero / togli", W/2, H - 10);
}

void renderLvlIncl(int y0, float ax, float ay, float az){
  float ang = atan2f(ay, sqrtf(ax * ax + az * az)) * 57.2958f;
  lastAng = ang;
  float shown = inclHold ? inclHeld : ang - (angTared ? angOffset : 0.0f);
  if (!inclHold && fabsf(shown) > fabsf(inclMax)) inclMax = shown;
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font7); canvas.setTextSize(0.7f);
  canvas.setTextColor(inclHold ? TFT_YELLOW : (fabsf(shown) < 0.5f ? TFT_GREEN : TFT_WHITE), COL_BG);
  char nb[12]; snprintf(nb, sizeof(nb), "%.1f", fabsf(shown)); canvas.drawString(nb, W/2, y0 + 22);
  canvas.setTextSize(1); canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG);
  char sb[32]; snprintf(sb, sizeof(sb), "gradi %s  max %.1f", shown < 0 ? "(-)" : "", fabsf(inclMax)); canvas.drawString(sb, W/2, y0 + 46);
  int cx = W/2, cy = y0 + 136, R = 58;
  canvas.drawLine(cx - R - 2, cy, cx + R + 2, cy, 0x3186);
  for (int a = -90; a <= 90; a += 15){
    float rad = a * 0.017453f; int len = (a % 45 == 0) ? 10 : 6;
    canvas.drawLine(cx + (int)((R - len) * sinf(rad)), cy - (int)((R - len) * cosf(rad)), cx + (int)(R * sinf(rad)), cy - (int)(R * cosf(rad)), 0x6B4D);
  }
  float rr = constrain(shown, -90.0f, 90.0f), rad = rr * 0.017453f;
  int ex = cx + (int)(R * sinf(rad)), ey = cy - (int)(R * cosf(rad));
  uint16_t nc = inclHold ? TFT_YELLOW : (angTared ? TFT_ORANGE : TFT_GREEN);
  canvas.drawWideLine(cx, cy, ex, ey, 3, nc); canvas.fillCircle(cx, cy, 4, TFT_WHITE);
  lbZero.lbl = angTared ? "TOGLI 0" : "ZERO"; lbHold.lbl = inclHold ? "SBLOCCA" : "BLOCCA";
  drawBtnC(lbZero, angTared ? TFT_ORANGE : lbZero.col); drawBtnC(lbHold, inclHold ? 0x8400 : lbHold.col);
}

void renderLvlVib(int y0){
  int cur = vibN ? vibHist[vibN - 1] : 0;
  // media degli ultimi 25 campioni (~1 s), meno ballerina del singolo valore
  long s = 0; int k = min(vibN, 25); for (int i = vibN - k; i < vibN; i++) s += vibHist[i];
  int avg = k ? s / k : 0;
  uint16_t c = avg < 20 ? TFT_GREEN : avg < 80 ? TFT_YELLOW : TFT_RED;
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(c, COL_BG);
  canvas.drawString(String(avg).c_str(), W/2, y0 + 16);
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("milli-g (media 1 s)", W/2, y0 + 34);
  canvas.setTextColor(avg < 20 ? TFT_GREEN : avg < 80 ? TFT_YELLOW : TFT_RED, COL_BG);
  canvas.drawString(avg < 20 ? "fermo" : avg < 80 ? "vibra un po'" : "vibra forte", W/2, y0 + 48);
  // grafico
  const int gx = 4, gw = W - 8, gy = y0 + 60, gh = 110;
  canvas.drawRect(gx, gy, gw, gh, COL_LINE);
  int scale = max(100, vibPeak);   // fondo scala: il picco (almeno 100 mg)
  for (int i = 0; i < vibN; i++){
    int x = gx + 1 + i * (gw - 3) / (VIB_N - 1);
    int h = min(gh - 2, vibHist[i] * (gh - 2) / scale);
    canvas.drawFastVLine(x, gy + gh - 1 - h, h, vibHist[i] < 20 ? TFT_GREEN : vibHist[i] < 80 ? TFT_YELLOW : TFT_RED);
  }
  char b[24]; snprintf(b, sizeof(b), "%d mg", vibPeak); wifiRow(gy + gh + 4, "picco", b, TFT_WHITE);
  snprintf(b, sizeof(b), "%d mg", cur); wifiRow(gy + gh + 16, "adesso", b, COL_MUTED);
  canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("tocco: azzera il picco", W/2, H - 10);
}

void renderLevel(){
  float ax, ay, az; levelSample(ax, ay, az);
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  char t[32]; snprintf(t, sizeof(t), "%s  %d/4", LVL_VIEW[levelMode], levelMode + 1);
  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(t, W/2, BAR_H + 8);
  int y0 = BAR_H + 18;
  switch (levelMode){
    case LVL_BUBBLE: renderLvlBubble(y0, ax, ay, az); break;
    case LVL_TUBE:   renderLvlTube(y0, ax, ay, az);   break;
    case LVL_INCL:   renderLvlIncl(y0, ax, ay, az);   break;
    default:         renderLvlVib(y0);                break;
  }
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}

void levelKey2(){ levelMode = (levelMode + 1) % 4; lvlArmAt = 0; lvlWasLevel = false; }
void levelTap(int x, int y){
  if (levelMode == LVL_BUBBLE){
    if (!levelDouble()) return;
    if (lvlCal){ lvlCal = false; lvlCalX = lvlCalY = 0; }
    else { lvlCal = true; lvlCalX = sAx; lvlCalY = sAy; M5.Speaker.tone(2200, 80); }
    levelSaveCal();
  } else if (levelMode == LVL_TUBE){
    if (!levelDouble()) return;
    tubeZero = tubeZero != 0 ? 0 : atan2f(sAx, sqrtf(sAy * sAy + sAz * sAz)) * 57.2958f;
  } else if (levelMode == LVL_INCL){
    if (hit(lbZero, x, y)){ if (!angTared){ angOffset = lastAng; angTared = true; } else { angTared = false; angOffset = 0; } inclMax = 0; }
    else if (hit(lbHold, x, y)){ inclHold = !inclHold; if (inclHold){ inclHeld = lastAng - (angTared ? angOffset : 0.0f); M5.Speaker.tone(2200, 50); } }
  } else { vibPeak = 0; }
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
// ================= PAGINA IR: TELECOMANDO TV =================
// KEY2 cambia vista: TELECOMANDO (power, volume, canali, muto, sorgente), NAVIGA
// (frecce, OK, menu, indietro), NUMERI, MARCA. Codici standard delle marche: alcuni
// modelli ne usano di diversi. "Tutte" manda solo l'accensione/spegnimento multi-marca.
enum { IRK_POWER, IRK_VOLUP, IRK_VOLDN, IRK_MUTE, IRK_CHUP, IRK_CHDN, IRK_INPUT,
       IRK_UP, IRK_DOWN, IRK_LEFT, IRK_RIGHT, IRK_OK, IRK_MENU, IRK_BACK,
       IRK_N0, IRK_N1, IRK_N2, IRK_N3, IRK_N4, IRK_N5, IRK_N6, IRK_N7, IRK_N8, IRK_N9, IRK_COUNT };
enum { IRB_SAMSUNG, IRB_LG, IRB_SONY, IRB_PANASONIC, IRB_PHILIPS, IRB_ALL, IRB_COUNT };
const char* IR_BRAND[] = { "Samsung", "LG", "Sony", "Panasonic", "Philips", "Tutte (solo power)" };
// 0 = tasto che quella marca non ha. Philips: comando RC6 (indirizzo 0).
const uint64_t IR_CODES[IRB_COUNT - 1][IRK_COUNT] = {
  { 0xE0E040BF, 0xE0E0E01F, 0xE0E0D02F, 0xE0E0F00F, 0xE0E048B7, 0xE0E008F7, 0xE0E0807F,     // Samsung
    0xE0E006F9, 0xE0E08679, 0xE0E0A659, 0xE0E046B9, 0xE0E016E9, 0xE0E058A7, 0xE0E01AE5,
    0xE0E08877, 0xE0E020DF, 0xE0E0A05F, 0xE0E0609F, 0xE0E010EF, 0xE0E0906F, 0xE0E050AF, 0xE0E030CF, 0xE0E0B04F, 0xE0E0708F },
  { 0x20DF10EF, 0x20DF40BF, 0x20DFC03F, 0x20DF906F, 0x20DF00FF, 0x20DF807F, 0x20DFD02F,     // LG (NEC)
    0x20DF02FD, 0x20DF827D, 0x20DFE01F, 0x20DF609F, 0x20DF22DD, 0x20DFC23D, 0x20DF14EB,
    0x20DF08F7, 0x20DF8877, 0x20DF48B7, 0x20DFC837, 0x20DF28D7, 0x20DFA857, 0x20DF6897, 0x20DFE817, 0x20DF18E7, 0x20DF9867 },
  { 0xA90, 0x490, 0xC90, 0x290, 0x090, 0x890, 0xA50,                                       // Sony (SIRC 12 bit)
    0x2F0, 0xAF0, 0x2D0, 0xCD0, 0xA70, 0x070, 0,
    0x910, 0x010, 0x810, 0x410, 0xC10, 0x210, 0xA10, 0x610, 0xE10, 0x110 },
  { 0x40040100BCBD, 0x400401000405, 0x400401008485, 0x400401004C4D, 0x400401002C2D, 0x40040100ACAD, 0x40040100A0A1,   // Panasonic
    0x400401005253, 0x40040100D2D3, 0x400401007273, 0x40040100F2F3, 0x400401009293, 0x400401004A4B, 0x400401002B2A,
    0x400401009899, 0x400401000809, 0x400401008889, 0x400401004849, 0x40040100C8C9, 0x400401002829, 0x40040100A8A9, 0x400401006869, 0x40040100E8E9, 0x400401001819 },
  { 0x0C, 0x10, 0x11, 0x0D, 0x20, 0x21, 0x38,                                              // Philips (RC6)
    0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x54, 0x0A,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09 },
};
enum { IV_MAIN, IV_NAV, IV_NUM, IV_BRAND };
const int IR_VIEWS = 4;
const char* IR_VIEW_NAME[] = { "TELECOMANDO", "NAVIGA", "NUMERI", "MARCA TV" };
int irView = IV_MAIN, irBrand = IRB_SAMSUNG;
int irLastKey = -1; uint32_t irLastAt = 0;   // tasto appena premuto (si illumina)
bool rc6Toggle = false;
Preferences irPrefs;
void irLoadBrand(){ irPrefs.begin("ir", true); irBrand = constrain(irPrefs.getInt("brand", IRB_SAMSUNG), 0, IRB_COUNT - 1); irPrefs.end(); }
void irSaveBrand(){ irPrefs.begin("ir", false); irPrefs.putInt("brand", irBrand); irPrefs.end(); }

bool irHasKey(int k){ return irBrand == IRB_ALL ? k == IRK_POWER : (irBrand == IRB_PHILIPS || IR_CODES[irBrand][k] != 0); }
void irSendKey(int k){
  irInit();
  irLastKey = k; irLastAt = millis();
  if (irBrand == IRB_ALL){ if (k == IRK_POWER){ if (irMode) irTvOn(); else irTvOff(); irMode ^= 1; } return; }
  uint64_t c = IR_CODES[irBrand][k];
  if (!c && !(irBrand == IRB_PHILIPS)) { irState = "tasto non disponibile"; irMsg = millis(); return; }
  switch (irBrand){
    case IRB_SAMSUNG:   irsend.sendSAMSUNG(c, 32); break;
    case IRB_LG:        irsend.sendNEC(c, 32); break;
    case IRB_SONY:      irsend.sendSony(c, 12, 2); break;
    case IRB_PANASONIC: irsend.sendPanasonic64(c, 48); break;
    case IRB_PHILIPS: {   // RC6 mode 0: il bit di toggle cambia a ogni pressione nuova
      uint64_t d = irsend.encodeRC6(0, (uint8_t)c, kRC6Mode0Bits);
      if (rc6Toggle) d = irsend.toggleRC6(d, kRC6Mode0Bits);
      irsend.sendRC6(d, kRC6Mode0Bits);
      break;
    }
  }
  setLed(true);
}

// ---- pulsanti ----
const int IY0 = BAR_H + 18;
IrBtn IR_MAIN[] = {
  {  6, IY0 + 4,  36, 24, IRK_MUTE,  "MUTO" },
  { 93, IY0 + 4,  36, 24, IRK_INPUT, "SORG" },
  {  8, IY0 + 60, 54, 38, IRK_VOLUP, "+" },
  {  8, IY0 +118, 54, 38, IRK_VOLDN, "-" },
  { 73, IY0 + 60, 54, 38, IRK_CHUP,  "+" },
  { 73, IY0 +118, 54, 38, IRK_CHDN,  "-" },
};
const int IR_PWR_X = W/2, IR_PWR_Y = IY0 + 24, IR_PWR_R = 20;
IrBtn IR_NAV[] = {
  { 47, IY0 + 6,  41, 36, IRK_UP,    "^" },
  {  4, IY0 + 46, 41, 40, IRK_LEFT,  "<" },
  { 47, IY0 + 46, 41, 40, IRK_OK,    "OK" },
  { 90, IY0 + 46, 41, 40, IRK_RIGHT, ">" },
  { 47, IY0 + 90, 41, 36, IRK_DOWN,  "v" },
  {  4, IY0 +140, 62, 28, IRK_MENU,  "MENU" },
  { 69, IY0 +140, 62, 28, IRK_BACK,  "INDIETRO" },
};
IrBtn IR_NUM[12];
void irNumInit(){
  const char* L[] = { "1","2","3","4","5","6","7","8","9","","0","" };
  for (int i = 0; i < 12; i++){
    int r = i / 3, c = i % 3;
    int key = i < 9 ? IRK_N1 + i : (i == 10 ? IRK_N0 : -1);
    IR_NUM[i] = { 4 + c * 44, IY0 + 8 + r * 38, 40, 34, key, L[i] };
  }
}

void irDrawBtn(const IrBtn& b, bool big){
  if (b.key < 0) return;
  bool lit = b.key == irLastKey && millis() - irLastAt < 180;
  bool ok = irHasKey(b.key);
  uint16_t bg = lit ? COL_ACCENT : (ok ? COL_PANEL : COL_BG);
  canvas.fillRoundRect(b.x, b.y, b.w, b.h, 6, bg);
  canvas.drawRoundRect(b.x, b.y, b.w, b.h, 6, ok ? COL_LINE : 0x2124);
  canvas.setTextDatum(middle_center);
  if (big) canvas.setTextFont(&fonts::Font4); else canvas.setTextFont(&fonts::Font0);
  canvas.setTextColor(lit ? TFT_BLACK : (ok ? TFT_WHITE : COL_LINE), bg);
  canvas.drawString(b.lbl, b.x + b.w/2, b.y + b.h/2 + (big ? 1 : 0));
  canvas.setTextFont(&fonts::Font0);
}
int irHit(IrBtn* bs, int n, int x, int y){
  for (int i = 0; i < n; i++) if (bs[i].key >= 0 && x >= bs[i].x && x < bs[i].x + bs[i].w && y >= bs[i].y && y < bs[i].y + bs[i].h) return bs[i].key;
  return -1;
}

void renderIr(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  char t[30]; snprintf(t, sizeof(t), "%s  %d/%d", IR_VIEW_NAME[irView], irView + 1, IR_VIEWS);
  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(t, W/2, BAR_H + 8);
  if (irView == IV_MAIN){
    bool lit = irLastKey == IRK_POWER && millis() - irLastAt < 180;
    uint16_t pc = irBrand == IRB_ALL ? (irMode ? TFT_DARKGREEN : TFT_RED) : TFT_RED;
    canvas.fillCircle(IR_PWR_X, IR_PWR_Y, IR_PWR_R, lit ? COL_ACCENT : pc);
    canvas.drawCircle(IR_PWR_X, IR_PWR_Y, IR_PWR_R, TFT_WHITE);
    drawPower(IR_PWR_X, IR_PWR_Y, 11, TFT_WHITE);
    for (auto& b : IR_MAIN) irDrawBtn(b, b.lbl[0] == '+' || b.lbl[0] == '-');
    canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("VOL", 35, IY0 + 108); canvas.drawString("CH", 100, IY0 + 108);
  } else if (irView == IV_NAV){
    for (auto& b : IR_NAV) irDrawBtn(b, b.lbl[1] == 0 && b.key != IRK_MENU);
  } else if (irView == IV_NUM){
    for (auto& b : IR_NUM) irDrawBtn(b, true);
  } else {
    for (int i = 0; i < IRB_COUNT; i++){
      int y = IY0 + 2 + i * 26;
      bool sel = i == irBrand;
      canvas.fillRoundRect(4, y, W - 8, 23, 4, sel ? 0x0A69 : COL_PANEL);
      canvas.setTextDatum(middle_left); canvas.setTextColor(sel ? COL_ACCENT : TFT_WHITE, sel ? 0x0A69 : COL_PANEL);
      canvas.drawString(IR_BRAND[i], 12, y + 12);
      if (sel){ canvas.setTextDatum(middle_right); canvas.drawString("*", W - 12, y + 12); }
    }
  }
  canvas.setTextDatum(middle_center);
  if (irMsg && millis() - irMsg < 1500){ canvas.setTextColor(TFT_YELLOW, COL_BG); canvas.drawString(irState, W/2, H - 26); }
  else if (irView != IV_BRAND){ canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString(IR_BRAND[irBrand], W/2, H - 26); }
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString(irView == IV_BRAND ? "tocca la tua TV" : irView == IV_MAIN ? "tieni premuto VOL/CH" : "KEY2: vista dopo", W/2, H - 12);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}

int irKeyAt(int x, int y){
  if (irView == IV_MAIN){
    if ((x - IR_PWR_X) * (x - IR_PWR_X) + (y - IR_PWR_Y) * (y - IR_PWR_Y) < (IR_PWR_R + 4) * (IR_PWR_R + 4)) return IRK_POWER;
    return irHit(IR_MAIN, sizeof(IR_MAIN) / sizeof(IR_MAIN[0]), x, y);
  }
  if (irView == IV_NAV) return irHit(IR_NAV, sizeof(IR_NAV) / sizeof(IR_NAV[0]), x, y);
  if (irView == IV_NUM) return irHit(IR_NUM, 12, x, y);
  return -1;
}
void irTap(int x, int y){
  if (irView == IV_BRAND){
    int i = (y - IY0 - 2) / 26;
    if (y >= IY0 && i >= 0 && i < IRB_COUNT){ irBrand = i; irSaveBrand(); irState = "marca salvata"; irMsg = millis(); }
    return;
  }
  int k = irKeyAt(x, y);
  if (k < 0) return;
  rc6Toggle = !rc6Toggle;   // pressione nuova
  irSendKey(k);
}
// tenendo premuto VOL+/- o CH+/- il tasto si ripete (dopo 450 ms, ogni 160 ms)
void irHold(bool down, int x, int y){
  static uint32_t since = 0, last = 0; static int key = -1;
  if (!down || irView != IV_MAIN){ key = -1; return; }
  int k = irKeyAt(x, y);
  if (k != IRK_VOLUP && k != IRK_VOLDN && k != IRK_CHUP && k != IRK_CHDN){ key = -1; return; }
  if (k != key){ key = k; since = last = millis(); return; }   // il primo invio l'ha gia' fatto irTap
  if (millis() - since > 450 && millis() - last > 160){ last = millis(); irSendKey(k); render(); }
}
void irKey2(){ irView = (irView + 1) % IR_VIEWS; }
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
// ================= PAGINA SETUP: ORA / BATTERIA / SCHERMO E SUONO / SISTEMA =================
const char* SETUP_VIEW[] = { "ORA", "BATTERIA", "SCHERMO E SUONO", "SISTEMA" };
// volume (salvato) e pagina all'accensione
const uint8_t VOL_V[] = { 0, 60, 150, 255 };
const char* VOL_N[] = { "muto", "basso", "medio", "alto" };
int volIdx = 2, startPage = PG_COMP;
void setupLoadPrefs(){
  cfgPrefs.begin("cfg", true);
  volIdx = constrain(cfgPrefs.getInt("vol", 2), 0, 3);
  startPage = constrain(cfgPrefs.getInt("start", PG_COMP), 0, PG_COUNT - 1);
  cfgPrefs.end();
  M5.Speaker.setVolume(VOL_V[volIdx]);
}
void setupSaveInt(const char* k, int v){ cfgPrefs.begin("cfg", false); cfgPrefs.putInt(k, v); cfgPrefs.end(); }

// storico della batteria: un campione al minuto, ultime 4 ore
#define BAT_N 240
int8_t batHist[BAT_N]; int batN = 0; uint32_t batAt = 0;
void batteryLog(){
  if (gLevel < 0 || (batN && millis() - batAt < 60000)) return;
  batAt = millis();
  if (batN == BAT_N){ memmove(batHist, batHist + 1, BAT_N - 1); batN--; }
  batHist[batN++] = gChg ? -gLevel - 1 : gLevel;   // negativo = in carica (per colorare il grafico)
}
// minuti rimasti stimati dalla discesa dell'ultima ora (-1 se non si sa)
int batteryEta(){
  if (gChg || batN < 20) return -1;
  int n = min(batN, 60), a = batHist[batN - n], b = batHist[batN - 1];
  if (a < 0 || b < 0 || a <= b) return -1;          // in carica nel mezzo o non scende
  float perMin = (a - b) / (float)(n - 1);
  return (int)(b / perMin);
}

TBtn stHm  = { 4,   0, 30, 30, "H-", TFT_NAVY };
TBtn stHp  = { 36,  0, 30, 30, "H+", TFT_NAVY };
TBtn stMm  = { 69,  0, 30, 30, "M-", TFT_NAVY };
TBtn stMp  = { 101, 0, 30, 30, "M+", TFT_NAVY };
TBtn stNtp = { 4,   0, W - 8, 30, "ORA DA INTERNET (NTP)", TFT_DARKGREEN };
TBtn stForget = { 4, 0, 62, 26, "DIMENTICA", 0x4208 };
TBtn stReboot = { 69, 0, 62, 26, "RIAVVIA", 0x8000 };
uint32_t stArmAt = 0; int stArm = 0;   // doppio tocco per DIMENTICA (1) e RIAVVIA (2)

void renderSetTime(int y0){
  struct tm ti; bool ok = getLocalTime(&ti, 5);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font7); canvas.setTextSize(0.78f); canvas.setTextColor(TFT_WHITE, COL_BG);
  char b[16]; if (ok) strftime(b, sizeof(b), "%H:%M", &ti); else strcpy(b, "--:--");
  canvas.drawString(b, W/2, y0 + 24);
  canvas.setTextSize(1); canvas.setTextFont(&fonts::Font2);
  if (ok){ snprintf(b, sizeof(b), ":%02d", ti.tm_sec); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString(b, W/2, y0 + 52); }
  static const char* GG[] = { "domenica", "lunedi'", "martedi'", "mercoledi'", "giovedi'", "venerdi'", "sabato" };
  if (ok){ char d[32]; snprintf(d, sizeof(d), "%s %d/%d/%d", GG[ti.tm_wday], ti.tm_mday, ti.tm_mon + 1, ti.tm_year + 1900); canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(d, W/2, y0 + 70); }
  canvas.setTextFont(&fonts::Font0);
  int y = y0 + 84;
  TBtn* adj[] = { &stHm, &stHp, &stMm, &stMp }; for (auto* bt : adj){ bt->y = y; drawBtn(*bt); }
  stNtp.y = y + 36; drawBtnC(stNtp, ntpBusy ? TFT_GREEN : stNtp.col);
  canvas.setTextDatum(middle_center); canvas.setTextColor(TFT_CYAN, COL_BG); canvas.drawString(ntpState, W/2, y + 76);
  canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("o la sincronizza l'app", W/2, y + 92);
}

void renderSetBatt(int y0){
  uint16_t c = gLevel > 50 ? TFT_GREEN : (gLevel > 20 ? TFT_ORANGE : TFT_RED);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font7); canvas.setTextSize(0.7f); canvas.setTextColor(c, COL_BG);
  canvas.drawString(gLevel >= 0 ? String(gLevel).c_str() : "--", W/2 - 8, y0 + 22);
  canvas.setTextSize(1); canvas.setTextFont(&fonts::Font4); canvas.drawString("%", W/2 + 38, y0 + 26);
  canvas.setTextFont(&fonts::Font0);
  int y = y0 + 48; char b[24];
  snprintf(b, sizeof(b), "%.2f V", M5.Power.getBatteryVoltage() / 1000.0f); wifiRow(y, "tensione", b, TFT_WHITE); y += 12;
  wifiRow(y, "stato", gChg ? "in carica (USB)" : (gLevel < 20 ? "batteria bassa" : "a batteria"), gChg ? TFT_YELLOW : TFT_WHITE); y += 12;
  int eta = batteryEta();
  if (eta >= 0){ snprintf(b, sizeof(b), "circa %dh %02dm", eta / 60, eta % 60); wifiRow(y, "autonomia", b, TFT_WHITE); }
  else wifiRow(y, "autonomia", gChg ? "-" : "calcolo...", COL_MUTED);
  y += 16;
  // grafico delle ultime 4 ore
  const int gx = 6, gw = W - 12, gh = 70;
  canvas.drawRect(gx, y, gw, gh, COL_LINE);
  for (int p = 25; p < 100; p += 25){ int yy = y + gh - p * gh / 100; canvas.drawFastHLine(gx + 1, yy, gw - 2, 0x2124); }
  for (int i = 0; i < batN; i++){
    int v = batHist[i] < 0 ? -batHist[i] - 1 : batHist[i];
    int x = gx + gw - 1 - (batN - 1 - i) * (gw - 2) / (BAT_N - 1);
    int h = v * (gh - 2) / 100;
    canvas.drawFastVLine(x, y + gh - 1 - h, h, batHist[i] < 0 ? TFT_YELLOW : (v > 50 ? TFT_GREEN : v > 20 ? TFT_ORANGE : TFT_RED));
  }
  canvas.setTextDatum(top_left); canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("-4h", gx, y + gh + 3);
  canvas.setTextDatum(top_right); canvas.drawString(batN ? "ora" : "raccolgo dati...", gx + gw, y + gh + 3);
  canvas.setTextDatum(top_left);
}

void renderSetScreen(int y0){
  canvas.setTextDatum(middle_left); canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("spegni schermo dopo", 6, y0 + 4);
  for (int i = 0; i < NUM_SCR; i++){
    TBtn b = { 4 + (i % 3) * 44, y0 + 12 + (i / 3) * 28, 40, 24, SCR_TLABEL[i], i == scrIdx ? (uint16_t)0x0A69 : (uint16_t)COL_PANEL };
    drawBtn(b);
  }
  int y = y0 + 76;
  canvas.setTextDatum(middle_left); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("volume", 6, y);
  for (int i = 0; i < 4; i++){
    TBtn b = { 4 + i * 33, y + 8, 30, 24, VOL_N[i], i == volIdx ? (uint16_t)0x0A69 : (uint16_t)COL_PANEL };
    drawBtn(b);
  }
  y += 48;
  canvas.setTextDatum(middle_left); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("all'accensione apri", 6, y);
  canvas.fillRoundRect(4, y + 8, W - 8, 28, 5, COL_PANEL);
  canvas.setTextDatum(middle_center); canvas.setTextColor(TFT_WHITE, COL_PANEL);
  canvas.drawString("<", 14, y + 22); canvas.drawString(">", W - 14, y + 22);
  canvas.setTextColor(COL_ACCENT, COL_PANEL); canvas.drawString(TITLE[startPage], W/2, y + 22);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("luminosita': solo on/off", W/2, y + 48);
}

void renderSetSys(int y0){
  int y = y0; char b[32];
  wifiRow(y, "firmware", FW_VERSION, COL_ACCENT); y += 12;
  snprintf(b, sizeof(b), "!%08lx", (unsigned long)myNodeId); wifiRow(y, "id Meshtastic", b, TFT_WHITE); y += 12;
  uint32_t up = millis() / 1000;
  snprintf(b, sizeof(b), "%lud %02lu:%02lu", (unsigned long)(up / 86400), (unsigned long)(up / 3600 % 24), (unsigned long)(up / 60 % 60)); wifiRow(y, "acceso da", b, TFT_WHITE); y += 12;
  snprintf(b, sizeof(b), "%lu KB", (unsigned long)(ESP.getFreeHeap() / 1024)); wifiRow(y, "RAM libera", b, TFT_WHITE); y += 12;
  snprintf(b, sizeof(b), "%d", gBleServer ? gBleServer->getConnectedCount() : 0); wifiRow(y, "collegati BLE", b, TFT_WHITE); y += 12;
  wifiRow(y, "PC (companion)", companionPcConnected() ? "si'" : "no", companionPcConnected() ? TFT_GREEN : COL_MUTED); y += 12;
  wifiRow(y, "GPS", gpsModuleConnected() ? (gps.location.isValid() ? "fix" : "senza fix") : "assente", gps.location.isValid() ? TFT_GREEN : COL_MUTED); y += 16;
  canvas.setTextDatum(top_left); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("rete WiFi salvata", 6, y); y += 11;
  canvas.setTextColor(gWifiSsid.length() ? TFT_CYAN : COL_MUTED, COL_BG); canvas.drawString(gWifiSsid.length() ? gWifiSsid.substring(0, 21).c_str() : "(nessuna)", 6, y);
  y += 16;
  stForget.y = y; stReboot.y = y;
  bool armF = stArm == 1 && millis() - stArmAt < 2500, armR = stArm == 2 && millis() - stArmAt < 2500;
  stForget.lbl = armF ? "CONFERMA" : "DIMENTICA"; stReboot.lbl = armR ? "CONFERMA" : "RIAVVIA";
  drawBtnC(stForget, armF ? TFT_ORANGE : stForget.col); drawBtnC(stReboot, armR ? TFT_RED : stReboot.col);
  canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("2 tocchi per confermare", W/2, y + 36);
}

void renderSetup(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  char t[32]; snprintf(t, sizeof(t), "%s  %d/4", SETUP_VIEW[setupMode], setupMode + 1);
  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(t, W/2, BAR_H + 8);
  int y0 = BAR_H + 20;
  switch (setupMode){
    case 0: renderSetTime(y0); break;
    case 1: renderSetBatt(y0); break;
    case 2: renderSetScreen(y0); break;
    default: renderSetSys(y0); break;
  }
  canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("KEY2: vista dopo", W/2, H - 8);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}

void setupTap(int x, int y){
  int y0 = BAR_H + 20;
  if (setupMode == 0){
    if (hit(stHm, x, y)) shiftTime(-3600); else if (hit(stHp, x, y)) shiftTime(3600);
    else if (hit(stMm, x, y)) shiftTime(-60); else if (hit(stMp, x, y)) shiftTime(60);
    else if (hit(stNtp, x, y)) ntpSyncUI();
  } else if (setupMode == 2){
    if (y >= y0 + 8 && y < y0 + 66){   // griglia del timeout (3 colonne x 2 righe)
      int r = (y - y0 - 8) / 28, c = constrain(x * 3 / W, 0, 2);
      scrIdx = constrain(r * 3 + c, 0, NUM_SCR - 1); setupSaveInt("scr", scrIdx); lastActivity = millis();
    } else if (y >= y0 + 80 && y < y0 + 110){   // volume (4 colonne)
      volIdx = constrain(x * 4 / W, 0, 3); M5.Speaker.setVolume(VOL_V[volIdx]); setupSaveInt("vol", volIdx);
      M5.Speaker.tone(2400, 80);
    } else if (y >= y0 + 128 && y < y0 + 164){  // pagina all'accensione
      startPage = (startPage + (x < W/2 ? PG_COUNT - 1 : 1)) % PG_COUNT; setupSaveInt("start", startPage);
    }
  } else if (setupMode == 3){
    bool f = hit(stForget, x, y), r = hit(stReboot, x, y);
    int which = f ? 1 : r ? 2 : 0;
    if (!which) return;
    if (stArm == which && millis() - stArmAt < 2500){
      stArm = 0;
      if (which == 1){ wifiCredsForget(); }
      else { canvas.fillSprite(TFT_BLACK); canvas.pushSprite(0, 0); delay(100); ESP.restart(); }
    } else { stArm = which; stArmAt = millis(); }
  }
}

// ================= PAGINA TORCIA: BIANCA / COLORE RGB / EFFETTI =================
// Il backlight del Nesso e' solo acceso/spento: luminosita' e colore li fa il riempimento.
enum { TM_WHITE, TM_COLOR, TM_FX };
const char* TORCH_MODE[] = { "BIANCA", "COLORE", "EFFETTI" };
int torchMode = TM_WHITE;
// bianca
const char* TW_NAME[] = { "fredda", "neutra", "calda" };
const uint8_t TW_RGB[3][3] = { {255,255,255}, {255,236,210}, {255,190,120} };
const char* TL_NAME[] = { "25%", "50%", "75%", "100%" };
const float TL_K[] = { 0.25f, 0.5f, 0.75f, 1.0f };
int torchTemp = 0, torchLevel = 3;
// colore (HSV, salvato)
float tHue = 0, tSat = 1, tVal = 1;
bool torchPicker = false; uint32_t torchPickAt = 0;
int torchDrag = -1;              // slider trascinato: 0 tinta, 1 saturazione, 2 luminosita'
bool torchWaitUp = false;        // il tocco che apre il selettore non deve spostare uno slider
// effetti
enum { FX_RAINBOW, FX_BREATH, FX_CANDLE, FX_SIREN, FX_STROBE, FX_SOS, FX_COUNT };
const char* FX_NAME[] = { "arcobaleno", "respiro", "candela", "sirena", "stroboscopio", "SOS" };
int torchFx = FX_RAINBOW;
const char* torchNote = ""; uint32_t torchNoteAt = 0;   // scritta che sparisce dopo 1,5 s
Preferences torchPrefs;

void torchLoad(){
  torchPrefs.begin("torch", true);
  torchMode = constrain(torchPrefs.getInt("mode", TM_WHITE), 0, 2);
  torchTemp = constrain(torchPrefs.getInt("temp", 0), 0, 2); torchLevel = constrain(torchPrefs.getInt("lvl", 3), 0, 3);
  tHue = torchPrefs.getFloat("h", 0); tSat = torchPrefs.getFloat("s", 1); tVal = torchPrefs.getFloat("v", 1);
  torchFx = constrain(torchPrefs.getInt("fx", 0), 0, FX_COUNT - 1);
  torchPrefs.end();
}
void torchSave(){
  torchPrefs.begin("torch", false);
  torchPrefs.putInt("mode", torchMode); torchPrefs.putInt("temp", torchTemp); torchPrefs.putInt("lvl", torchLevel);
  torchPrefs.putFloat("h", tHue); torchPrefs.putFloat("s", tSat); torchPrefs.putFloat("v", tVal); torchPrefs.putInt("fx", torchFx);
  torchPrefs.end();
}
void torchSay(const char* s){ torchNote = s; torchNoteAt = millis(); }

uint16_t rgb565(int r, int g, int b){ return ((constrain(r,0,255) & 0xF8) << 8) | ((constrain(g,0,255) & 0xFC) << 3) | (constrain(b,0,255) >> 3); }
void hsv2rgb(float h, float s, float v, int& r, int& g, int& b){
  h = fmodf(h, 360); if (h < 0) h += 360;
  float c = v * s, x = c * (1 - fabsf(fmodf(h / 60, 2) - 1)), m = v - c, rr, gg, bb;
  if (h < 60){ rr = c; gg = x; bb = 0; } else if (h < 120){ rr = x; gg = c; bb = 0; } else if (h < 180){ rr = 0; gg = c; bb = x; }
  else if (h < 240){ rr = 0; gg = x; bb = c; } else if (h < 300){ rr = x; gg = 0; bb = c; } else { rr = c; gg = 0; bb = x; }
  r = (rr + m) * 255; g = (gg + m) * 255; b = (bb + m) * 255;
}
uint16_t hsv565(float h, float s, float v){ int r, g, b; hsv2rgb(h, s, v, r, g, b); return rgb565(r, g, b); }

// colori pronti: h, s, v (l'ultimo e' il rosso scuro per la notte, non abbaglia)
const float SWATCH[8][3] = { {0,1,1}, {28,1,1}, {55,1,1}, {120,1,1}, {185,1,1}, {225,1,1}, {280,1,1}, {0,1,0.3f} };
const int SW_Y = 34, SW_W = 31, SW_H = 26, SL_X = 8, SL_W = W - 16, SL_H = 22;
const int SL_Y[3] = { 104, 140, 176 };
const char* SL_NAME[3] = { "TINTA", "SATURAZIONE", "LUMINOSITA'" };
TBtn tBtnOk = { 8, H - 30, W - 16, 22, "OK", 0x2A69 };

void torchOverlayText(uint16_t bg){
  if (!torchNote[0] || millis() - torchNoteAt > 1500) return;
  int r = ((bg >> 11) & 0x1F) * 8, g = ((bg >> 5) & 0x3F) * 4, b = (bg & 0x1F) * 8;
  uint16_t fg = (r * 3 + g * 6 + b) / 10 > 120 ? TFT_BLACK : TFT_WHITE;   // scritta leggibile sul colore
  canvas.setTextDatum(middle_center); canvas.setTextColor(fg);
  canvas.setTextFont(&fonts::Font0); canvas.drawString(TORCH_MODE[torchMode], W/2, H/2 - 16);
  canvas.setTextFont(&fonts::Font4); canvas.drawString(torchNote, W/2, H/2 + 8);
  canvas.setTextFont(&fonts::Font0); canvas.drawString("KEY2 = modo", W/2, H - 14);
  canvas.setTextDatum(top_left);
}

void renderTorchPicker(){
  uint16_t cur = hsv565(tHue, tSat, tVal);
  canvas.fillSprite(COL_BG);
  canvas.fillRoundRect(4, 4, W - 8, 24, 5, cur); canvas.drawRoundRect(4, 4, W - 8, 24, 5, TFT_WHITE);
  for (int i = 0; i < 8; i++){
    int x = 4 + (i % 4) * (SW_W + 1), y = SW_Y + (i / 4) * (SW_H + 4);
    canvas.fillRoundRect(x, y, SW_W - 1, SW_H, 4, hsv565(SWATCH[i][0], SWATCH[i][1], SWATCH[i][2]));
  }
  for (int k = 0; k < 3; k++){
    int y = SL_Y[k];
    for (int x = 0; x < SL_W; x++){
      float f = x / (float)(SL_W - 1);
      uint16_t c = k == 0 ? hsv565(f * 360, 1, 1) : k == 1 ? hsv565(tHue, f, tVal) : hsv565(tHue, tSat, f);
      canvas.drawFastVLine(SL_X + x, y, SL_H, c);
    }
    float v = k == 0 ? tHue / 360 : k == 1 ? tSat : tVal;
    int mx = SL_X + v * (SL_W - 1);
    canvas.fillRect(mx - 2, y - 3, 5, SL_H + 6, TFT_WHITE); canvas.drawRect(mx - 2, y - 3, 5, SL_H + 6, TFT_BLACK);
    canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(bottom_left); canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString(SL_NAME[k], SL_X, y - 4);
  }
  drawBtn(tBtnOk);
  canvas.setTextDatum(top_left);
}

void renderTorch(){
  uint32_t t = millis();
  uint16_t bg = TFT_BLACK;
  if (torchMode == TM_WHITE){
    const uint8_t* c = TW_RGB[torchTemp]; float k = TL_K[torchLevel];
    bg = rgb565(c[0] * k, c[1] * k, c[2] * k);
    canvas.fillSprite(bg);
  } else if (torchMode == TM_COLOR){
    if (torchPicker){ renderTorchPicker(); canvas.pushSprite(0, 0); return; }
    bg = hsv565(tHue, tSat, tVal); canvas.fillSprite(bg);
  } else {
    switch (torchFx){
      case FX_RAINBOW: bg = hsv565((t / 15) % 360, 1, 1); canvas.fillSprite(bg); break;
      case FX_BREATH: {
        float k = 0.12f + 0.88f * (0.5f + 0.5f * sinf(t * 2 * PI / 3500.0f));
        bg = hsv565(tHue, tSat, tVal * k); canvas.fillSprite(bg); break;
      }
      case FX_CANDLE: {   // fiamma: rumore smussato su un arancio caldo
        static float fl = 0.8f; fl = fl * 0.7f + (0.55f + (esp_random() % 1000) / 2200.0f) * 0.3f;
        bg = rgb565(255 * fl, 120 * fl, 25 * fl); canvas.fillSprite(bg); break;
      }
      case FX_SIREN: {
        bool a = (t / 300) % 2;
        canvas.fillRect(0, 0, W, H / 2, a ? TFT_RED : TFT_BLUE); canvas.fillRect(0, H / 2, W, H - H / 2, a ? TFT_BLUE : TFT_RED);
        bg = TFT_RED; break;
      }
      case FX_STROBE: bg = (t % 250) < 60 ? TFT_WHITE : TFT_BLACK; canvas.fillSprite(bg); break;   // 4 lampi al secondo
      case FX_SOS: {   // ... --- ...  (punto 200 ms, linea 600 ms, pausa 1,4 s)
        static const uint8_t pat[] = {1,0,1,0,1,0,0,0, 1,1,1,0,1,1,1,0,1,1,1,0,0,0, 1,0,1,0,1,0,0,0,0,0,0,0};
        int n = sizeof(pat); bg = pat[(t / 200) % n] ? TFT_WHITE : TFT_BLACK; canvas.fillSprite(bg); break;
      }
    }
  }
  torchOverlayText(bg);
  canvas.pushSprite(0, 0);
}

void torchKey2(){
  torchMode = (torchMode + 1) % 3; torchPicker = false; torchSave();
  torchSay(torchMode == TM_WHITE ? TL_NAME[torchLevel] : torchMode == TM_COLOR ? "tocca: scegli" : FX_NAME[torchFx]);
}
// tocco (solo alla pressione)
void torchTap(int x, int y){
  if (torchMode == TM_WHITE){
    if (y < H / 2){ torchTemp = (torchTemp + 1) % 3; torchSay(TW_NAME[torchTemp]); }
    else { torchLevel = (torchLevel + 1) % 4; torchSay(TL_NAME[torchLevel]); }
    torchSave();
  } else if (torchMode == TM_COLOR){
    if (!torchPicker){ torchPicker = true; torchPickAt = millis(); torchWaitUp = true; return; }
    torchPickAt = millis();
    if (hit(tBtnOk, x, y)){ torchPicker = false; torchSave(); return; }
    for (int i = 0; i < 8; i++){
      int sx = 4 + (i % 4) * (SW_W + 1), sy = SW_Y + (i / 4) * (SW_H + 4);
      if (x >= sx && x < sx + SW_W && y >= sy && y < sy + SW_H){ tHue = SWATCH[i][0]; tSat = SWATCH[i][1]; tVal = SWATCH[i][2]; return; }
    }
  } else { torchFx = (torchFx + 1) % FX_COUNT; torchSay(FX_NAME[torchFx]); torchSave(); }
}
// trascinamento sugli slider (colore) e chiusura automatica del selettore
void torchTouch(bool down, int x, int y){
  if (torchMode != TM_COLOR || !torchPicker) return;
  if (!down) torchWaitUp = false;
  if (torchWaitUp) return;
  if (!down){
    if (torchDrag >= 0){ torchDrag = -1; torchSave(); }
    if (millis() - torchPickAt > 8000){ torchPicker = false; torchSave(); }   // 8 s senza tocchi: torna alla luce
    return;
  }
  torchPickAt = millis();
  if (torchDrag < 0) for (int k = 0; k < 3; k++) if (y >= SL_Y[k] - 8 && y < SL_Y[k] + SL_H + 8) torchDrag = k;
  if (torchDrag < 0) return;
  float f = constrain((x - SL_X) / (float)(SL_W - 1), 0.0f, 1.0f);
  if (torchDrag == 0) tHue = f * 360; else if (torchDrag == 1) tSat = f; else tVal = max(f, 0.05f);
}
// ================= PAGINA CRONO: CRONOMETRO / TIMER / POMODORO =================
// KEY2 cambia vista, i comandi sono i due pulsanti in basso. Timer e pomodoro
// contano anche sulle altre pagine: allo scadere il Nesso accende lo schermo,
// torna qui e suona finche' non premi qualcosa.
enum { CV_SW, CV_TIMER, CV_POMO };
const char* CRONO_VIEW[] = { "CRONOMETRO", "TIMER", "POMODORO" };
int cronoView = CV_SW;
TBtn cBtnL = { 4,  H - 42, 62, 38, "", 0x2A69 };   // grandi: tutta la striscia in basso e' cliccabile
TBtn cBtnR = { 69, H - 42, 62, 38, "", 0x4208 };
const int CRONO_BTN_Y = H - 52;                   // sotto questa riga: meta' sinistra / destra

// --- cronometro con giri ---
#define MAX_LAPS 30
uint32_t laps[MAX_LAPS]; int lapN = 0; uint32_t lapMark = 0;   // lapMark = tempo totale all'ultimo giro
uint32_t swElapsed(){ return cronoAcc + (cronoRun ? millis() - cronoStart : 0); }

// --- timer ---
uint32_t tmSet = 5 * 60000UL;          // durata impostata
uint32_t tmLeftAcc = 5 * 60000UL;      // rimanente quando e' in pausa
uint32_t tmStartAt = 0; bool tmRun = false;
uint32_t timerLeft(){ if (!tmRun) return tmLeftAcc; uint32_t e = millis() - tmStartAt; return e >= tmLeftAcc ? 0 : tmLeftAcc - e; }
const uint16_t TM_PRESETS[] = { 1, 3, 5, 10, 15, 30 };

// --- pomodoro ---
enum { PH_WORK, PH_SHORT, PH_LONG };
const char* PH_NAME[] = { "LAVORO", "PAUSA", "PAUSA LUNGA" };
const uint32_t PH_MS[] = { 25 * 60000UL, 5 * 60000UL, 15 * 60000UL };
int pomPhase = PH_WORK, pomDone = 0;   // pomodori di lavoro completati
uint32_t pomLeftAcc = 25 * 60000UL, pomStartAt = 0; bool pomRun = false;
uint32_t pomLeft(){ if (!pomRun) return pomLeftAcc; uint32_t e = millis() - pomStartAt; return e >= pomLeftAcc ? 0 : pomLeftAcc - e; }

// --- sveglia ---
bool alarmOn = false; uint32_t alarmAt = 0; const char* alarmMsg = "";
void alarmStart(const char* msg, int view){
  alarmOn = true; alarmAt = millis(); alarmMsg = msg;
  wakeScreen(); lastActivity = millis();
  if (page != PG_CRONO){ page = PG_CRONO; onEnter(); }
  cronoView = view;
}
void alarmStop(){ alarmOn = false; M5.Speaker.stop(); }

// chiamata dal loop su qualsiasi pagina
void cronoPoll(){
  if (tmRun && timerLeft() == 0){ tmRun = false; tmLeftAcc = tmSet; alarmStart("TEMPO SCADUTO!", CV_TIMER); }
  if (pomRun && pomLeft() == 0){
    if (pomPhase == PH_WORK){ pomDone++; pomPhase = (pomDone % 4 == 0) ? PH_LONG : PH_SHORT; }
    else pomPhase = PH_WORK;
    pomLeftAcc = PH_MS[pomPhase]; pomStartAt = millis();   // la fase dopo parte da sola
    alarmStart(pomPhase == PH_WORK ? "SI TORNA AL LAVORO" : "PAUSA!", CV_POMO);
  }
  if (alarmOn){
    uint32_t e = millis() - alarmAt;
    if (e > 30000){ alarmStop(); return; }                  // dopo 30 s smette da sola
    static uint32_t lastBeep = 0;
    if (millis() - lastBeep > 700){ lastBeep = millis(); M5.Speaker.tone((e / 700) % 2 ? 2400 : 3000, 250); }
  }
}

String fmtMs(uint32_t ms, bool tenths){   // h:mm:ss / mm:ss (+ .d)
  uint32_t s = ms / 1000, h = s / 3600, m = (s / 60) % 60; s %= 60;
  char b[16];
  if (h) snprintf(b, sizeof(b), "%lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
  else snprintf(b, sizeof(b), "%02lu:%02lu", (unsigned long)m, (unsigned long)s);
  String r = b;
  if (tenths) r += "." + String((ms / 100) % 10);
  return r;
}
void cronoBig(uint32_t ms, int y, uint16_t col){
  uint32_t s = ms / 1000; char b[12];
  canvas.setTextDatum(middle_center); canvas.setTextColor(col, COL_BG);
  if (s >= 3600){ snprintf(b, sizeof(b), "%lu:%02lu", (unsigned long)(s / 3600), (unsigned long)((s / 60) % 60)); }
  else snprintf(b, sizeof(b), "%02lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
  canvas.setTextFont(&fonts::Font7); canvas.setTextSize(0.78f);
  canvas.drawString(b, W/2, y);
  canvas.setTextSize(1); canvas.setTextFont(&fonts::Font0);
}
void cronoBtn(TBtn& b, const char* lbl, uint16_t col){ b.lbl = lbl; drawBtnC(b, col); }

void renderCronoSw(int y0){
  uint32_t e = swElapsed();
  cronoBig(e, y0 + 26, cronoRun ? TFT_GREEN : TFT_WHITE);
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(cronoRun ? TFT_GREEN : COL_MUTED, COL_BG);
  char c[6]; snprintf(c, sizeof(c), ".%02lu", (unsigned long)((e / 10) % 100));
  canvas.drawString(c, W/2, y0 + 58); canvas.setTextFont(&fonts::Font0);
  if (lapN){
    int best = 0, worst = 0;
    for (int i = 1; i < lapN; i++){ if (laps[i] < laps[best]) best = i; if (laps[i] > laps[worst]) worst = i; }
    int y = y0 + 74;
    uint32_t cur = e - lapMark;   // giro in corso
    canvas.setTextDatum(top_left);  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(("giro " + String(lapN + 1)).c_str(), 8, y);
    canvas.setTextDatum(top_right); canvas.drawString(fmtMs(cur, true).c_str(), W - 8, y); y += 12;
    for (int i = lapN - 1; i >= 0 && y < H - 50; i--, y += 11){
      uint16_t col = lapN > 1 && i == best ? TFT_GREEN : lapN > 1 && i == worst ? TFT_RED : TFT_WHITE;
      canvas.setTextDatum(top_left);  canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString(("giro " + String(i + 1)).c_str(), 8, y);
      canvas.setTextDatum(top_right); canvas.setTextColor(col, COL_BG);    canvas.drawString(fmtMs(laps[i], true).c_str(), W - 8, y);
    }
  } else if (!cronoRun && e == 0){
    canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("GIRO segna i tempi", W/2, y0 + 100); canvas.drawString("parziali (max 30)", W/2, y0 + 112);
  }
  cronoBtn(cBtnL, cronoRun ? "PAUSA" : (e ? "RIPRENDI" : "AVVIA"), cronoRun ? 0x8200 : 0x0400);
  cronoBtn(cBtnR, cronoRun ? "GIRO" : "AZZERA", 0x4208);
}

TBtn tmMinM = { 4,  0, 30, 28, "-1m",  0x4208 };
TBtn tmMinS = { 36, 0, 30, 28, "-10s", 0x4208 };
TBtn tmPlsS = { 69, 0, 30, 28, "+10s", 0x4208 };
TBtn tmPlsM = { 101,0, 30, 28, "+1m",  0x4208 };
void renderCronoTimer(int y0){
  uint32_t left = timerLeft();
  bool started = tmRun || tmLeftAcc != tmSet;
  cronoBig(left, y0 + 26, tmRun ? (left < 10000 ? TFT_ORANGE : TFT_GREEN) : TFT_WHITE);
  if (started){
    float f = tmSet ? 1.0f - left / (float)tmSet : 0;
    canvas.drawRoundRect(8, y0 + 54, W - 16, 10, 4, COL_LINE);
    canvas.fillRoundRect(9, y0 + 55, (W - 18) * f, 8, 3, tmRun ? TFT_GREEN : COL_MUTED);
    canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString(("di " + fmtMs(tmSet, false)).c_str(), W/2, y0 + 74);
    if (tmRun){
      time_t end = time(nullptr) + left / 1000; struct tm* t = localtime(&end);
      char b[24]; snprintf(b, sizeof(b), "suona alle %02d:%02d", t ? t->tm_hour : 0, t ? t->tm_min : 0);
      canvas.drawString(b, W/2, y0 + 88);
    }
  } else {
    int y = y0 + 50;
    TBtn* adj[] = { &tmMinM, &tmMinS, &tmPlsS, &tmPlsM };
    for (auto* b : adj){ b->y = y; drawBtn(*b); }
    for (int i = 0; i < 6; i++){
      TBtn p = { 4 + (i % 3) * 44, y + 33 + (i / 3) * 32, 40, 28, "", (uint32_t)TM_PRESETS[i] * 60000UL == tmSet ? (uint16_t)0x0A69 : (uint16_t)COL_PANEL };
      char l[8]; snprintf(l, sizeof(l), "%u min", TM_PRESETS[i]); p.lbl = l; drawBtn(p);
    }
  }
  cronoBtn(cBtnL, tmRun ? "PAUSA" : (started ? "RIPRENDI" : "AVVIA"), tmRun ? 0x8200 : 0x0400);
  cronoBtn(cBtnR, "AZZERA", 0x4208);
}

void renderCronoPomo(int y0){
  uint16_t pc = pomPhase == PH_WORK ? TFT_RED : TFT_GREEN;
  canvas.setTextDatum(middle_center); canvas.setTextFont(&fonts::Font2); canvas.setTextColor(pc, COL_BG);
  canvas.drawString(PH_NAME[pomPhase], W/2, y0 + 4); canvas.setTextFont(&fonts::Font0);
  uint32_t left = pomLeft();
  cronoBig(left, y0 + 36, pomRun ? TFT_WHITE : COL_MUTED);
  float f = 1.0f - left / (float)PH_MS[pomPhase];
  canvas.drawRoundRect(8, y0 + 62, W - 16, 10, 4, COL_LINE);
  canvas.fillRoundRect(9, y0 + 63, (W - 18) * f, 8, 3, pc);
  // pomodori del giro di 4 (uno pieno per ogni lavoro finito)
  int inSet = pomDone % 4; if (pomPhase == PH_LONG && pomDone > 0 && inSet == 0) inSet = 4;
  for (int i = 0; i < 4; i++){
    int cx = 30 + i * 25, cy = y0 + 92;
    if (i < inSet){ canvas.fillCircle(cx, cy, 8, TFT_RED); canvas.fillTriangle(cx - 4, cy - 9, cx + 4, cy - 9, cx, cy - 5, TFT_GREEN); }
    else canvas.drawCircle(cx, cy, 8, COL_LINE);
  }
  canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString(("pomodori fatti: " + String(pomDone)).c_str(), W/2, y0 + 112);
  canvas.drawString("25 + 5, ogni 4: 15", W/2, y0 + 126);
  cronoBtn(cBtnL, pomRun ? "PAUSA" : (pomLeftAcc != PH_MS[pomPhase] ? "RIPRENDI" : "AVVIA"), pomRun ? 0x8200 : 0x0400);
  cronoBtn(cBtnR, "SALTA", 0x4208);
}

void renderCrono(){
  canvas.fillSprite(COL_BG); statusBar();
  int y0 = BAR_H + 18;
  if (alarmOn){   // schermata della sveglia: lampeggia
    bool on = (millis() / 350) % 2;
    canvas.fillRect(0, BAR_H, W, H - BAR_H, on ? TFT_ORANGE : COL_BG);
    canvas.setTextDatum(middle_center); canvas.setTextFont(&fonts::Font2);
    canvas.setTextColor(on ? TFT_BLACK : TFT_ORANGE);
    canvas.drawString(alarmMsg, W/2, H/2 - 10);
    canvas.setTextFont(&fonts::Font0); canvas.drawString("tocca per fermare", W/2, H/2 + 14);
    canvas.setTextDatum(top_left); canvas.pushSprite(0, 0); return;
  }
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  char t[30]; snprintf(t, sizeof(t), "%s  %d/3", CRONO_VIEW[cronoView], cronoView + 1);
  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(t, W/2, BAR_H + 8);
  // pallini: cosa sta contando in sottofondo
  if (cronoRun && cronoView != CV_SW) canvas.fillCircle(6, BAR_H + 8, 3, TFT_GREEN);
  if (tmRun && cronoView != CV_TIMER) canvas.fillCircle(W - 14, BAR_H + 8, 3, TFT_ORANGE);
  if (pomRun && cronoView != CV_POMO) canvas.fillCircle(W - 6, BAR_H + 8, 3, TFT_RED);
  switch (cronoView){
    case CV_SW:    renderCronoSw(y0);    break;
    case CV_TIMER: renderCronoTimer(y0); break;
    case CV_POMO:  renderCronoPomo(y0);  break;
  }
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}

void cronoKey2(){ cronoView = (cronoView + 1) % 3; }
void cronoTap(int x, int y){
  bool L = y >= CRONO_BTN_Y && x < W/2, R = y >= CRONO_BTN_Y && x >= W/2;
  if (cronoView == CV_SW){
    if (L){ if (cronoRun){ cronoAcc += millis() - cronoStart; cronoRun = false; } else { cronoStart = millis(); cronoRun = true; } }
    else if (R){
      if (cronoRun){   // giro
        uint32_t e = swElapsed();
        if (lapN == MAX_LAPS){ memmove(laps, laps + 1, (MAX_LAPS - 1) * 4); lapN--; }
        laps[lapN++] = e - lapMark; lapMark = e; M5.Speaker.tone(2600, 30);
      } else { cronoAcc = 0; lapN = 0; lapMark = 0; }
    }
  } else if (cronoView == CV_TIMER){
    bool started = tmRun || tmLeftAcc != tmSet;
    if (L){ if (tmRun){ tmLeftAcc = timerLeft(); tmRun = false; } else if (tmLeftAcc > 0){ tmStartAt = millis(); tmRun = true; } }
    else if (R){ tmRun = false; tmLeftAcc = tmSet; }
    else if (!started){
      // zone a griglia senza buchi: riga dei +/- (4 colonne), poi due righe di preset (3 colonne)
      int ry = tmMinM.y;
      if (y >= ry - 6 && y < ry + 31){
        const long D[4] = { -60000, -10000, 10000, 60000 };
        long v = (long)tmSet + D[constrain(x * 4 / W, 0, 3)];
        tmSet = constrain(v, 10000L, 24L * 3600000L); tmLeftAcc = tmSet; return;
      }
      if (y >= ry + 31 && y < CRONO_BTN_Y){
        int r = (y - ry - 31) / 32, c = constrain(x * 3 / W, 0, 2);
        if (r >= 0 && r < 2){ tmSet = TM_PRESETS[r * 3 + c] * 60000UL; tmLeftAcc = tmSet; return; }
      }
    }
  } else {
    if (L){ if (pomRun){ pomLeftAcc = pomLeft(); pomRun = false; } else { pomStartAt = millis(); pomRun = true; } }
    else if (R){   // salta alla fase dopo (senza contare il pomodoro)
      pomPhase = pomPhase == PH_WORK ? ((pomDone + 1) % 4 == 0 ? PH_LONG : PH_SHORT) : PH_WORK;
      pomLeftAcc = PH_MS[pomPhase]; pomStartAt = millis();
    }
  }
}
// ================= PAGINA GIOCO: BIGLIA / SERPENTE / RIFLESSI =================
// KEY2 cambia gioco. Ogni gioco: titolo (con record) -> partita -> fine; tocco = gioca.
enum { GM_MARBLE, GM_SNAKE, GM_REFLEX, GM_COUNT };
const char* GAME_NAME[] = { "BIGLIA", "SERPENTE", "RIFLESSI" };
const char* GAME_HELP[][2] = {
  { "inclina: prendi le", "stelle, evita i buchi" },
  { "trascina il dito", "verso dove vuoi andare" },
  { "tocca i cerchi", "prima che spariscano" },
};
enum { GS_TITLE, GS_PLAY, GS_OVER };
int gameSel = GM_MARBLE, gState = GS_TITLE, gRecord[GM_COUNT] = {0, 0, 0};
bool gNewRecord = false; uint32_t gOverAt = 0;
Preferences gamePrefs;
void gameLoad(){ gamePrefs.begin("game", true); for (int i = 0; i < GM_COUNT; i++){ char k[4] = {'r', (char)('0' + i), 0}; gRecord[i] = gamePrefs.getInt(k, 0); } gamePrefs.end(); }
void gameOver(){
  gState = GS_OVER; gOverAt = millis(); gNewRecord = gScore > gRecord[gameSel];
  if (gNewRecord){ gRecord[gameSel] = gScore; gamePrefs.begin("game", false); char k[4] = {'r', (char)('0' + gameSel), 0}; gamePrefs.putInt(k, gScore); gamePrefs.end(); }
  M5.Speaker.tone(gNewRecord ? 2800 : 600, gNewRecord ? 300 : 400);
}
const int GTOP = BAR_H + 14;   // sotto la barra e la riga del punteggio

// ---------------- BIGLIA ----------------
#define MAX_HOLES 8
int holeX[MAX_HOLES], holeY[MAX_HOLES], holeN = 0;
int bonusX = 0, bonusY = 0; uint32_t bonusUntil = 0;
uint32_t mbEnd = 0;
bool mbFree(int x, int y, int d){   // punto lontano da buchi e biglia
  for (int i = 0; i < holeN; i++){ int dx = x - holeX[i], dy = y - holeY[i]; if (dx*dx + dy*dy < d*d) return false; }
  int dx = x - (int)ballX, dy = y - (int)ballY; return dx*dx + dy*dy > d*d;
}
void mbSpot(int& x, int& y, int d){ for (int k = 0; k < 40; k++){ x = 12 + random(W - 24); y = GTOP + 12 + random(H - GTOP - 24); if (mbFree(x, y, d)) return; } }
void gameSpawnTarget(){ mbSpot(tgtX, tgtY, 24); }
void mbStart(){ ballX = W/2; ballY = H/2; ballVX = ballVY = 0; holeN = 0; bonusUntil = 0; gameSpawnTarget(); mbEnd = millis() + 60000; }
void mbFrame(){
  float ax = 0, ay = 0, az = 0; M5.Imu.update(); M5.Imu.getAccelData(&ax, &ay, &az);
  ballVX += ay * 1.4f; ballVY += ax * 1.4f; ballVX *= 0.90f; ballVY *= 0.90f;
  ballX += ballVX; ballY += ballVY;
  const int r = 5, top = GTOP + 1, bot = H - 2, lft = 2, rgt = W - 2;
  if (ballX < lft + r){ ballX = lft + r; ballVX = -ballVX * 0.5f; }
  if (ballX > rgt - r){ ballX = rgt - r; ballVX = -ballVX * 0.5f; }
  if (ballY < top + r){ ballY = top + r; ballVY = -ballVY * 0.5f; }
  if (ballY > bot - r){ ballY = bot - r; ballVY = -ballVY * 0.5f; }
  float dx = ballX - tgtX, dy = ballY - tgtY;
  if (dx*dx + dy*dy < (r + 7) * (r + 7)){
    gScore++; M5.Speaker.tone(2400, 40); gameSpawnTarget();
    if (gScore % 4 == 0 && holeN < MAX_HOLES){ mbSpot(holeX[holeN], holeY[holeN], 30); holeN++; }   // ogni 4 stelle un buco
    if (gScore % 5 == 0){ mbSpot(bonusX, bonusY, 24); bonusUntil = millis() + 4000; }               // ogni 5 una stella d'oro
  }
  if (bonusUntil > millis()){ dx = ballX - bonusX; dy = ballY - bonusY; if (dx*dx + dy*dy < (r + 7) * (r + 7)){ gScore += 3; bonusUntil = 0; M5.Speaker.tone(3200, 80); } }
  for (int i = 0; i < holeN; i++){ dx = ballX - holeX[i]; dy = ballY - holeY[i]; if (dx*dx + dy*dy < 7 * 7){ gameOver(); return; } }   // caduto nel buco
  if (millis() >= mbEnd){ gameOver(); return; }
}
void drawStar(int cx, int cy, int r, uint16_t c){
  for (int k = 0; k < 5; k++){
    float a = -PI / 2 + k * 2 * PI / 5, a2 = a + PI / 5, a0 = a - PI / 5;
    canvas.fillTriangle(cx + r * cosf(a), cy + r * sinf(a), cx + r * 0.4f * cosf(a2), cy + r * 0.4f * sinf(a2), cx + r * 0.4f * cosf(a0), cy + r * 0.4f * sinf(a0), c);
  }
  canvas.fillCircle(cx, cy, r * 0.42f, c);
}
void mbDraw(){
  for (int i = 0; i < holeN; i++){ canvas.fillCircle(holeX[i], holeY[i], 9, 0x2000); canvas.drawCircle(holeX[i], holeY[i], 9, TFT_RED); }
  drawStar(tgtX, tgtY, 7, TFT_YELLOW);
  if (bonusUntil > millis() && ((bonusUntil - millis()) > 1200 || (millis() / 120) % 2)) drawStar(bonusX, bonusY, 9, TFT_ORANGE);
  canvas.fillCircle((int)ballX, (int)ballY, 5, TFT_CYAN); canvas.drawCircle((int)ballX, (int)ballY, 5, TFT_WHITE);
  canvas.setTextDatum(middle_right); canvas.setTextColor(COL_MUTED, COL_BG);
  uint32_t left = mbEnd > millis() ? (mbEnd - millis()) / 1000 + 1 : 0;
  canvas.drawString((String(left) + " s").c_str(), W - 4, BAR_H + 7);
}

// ---------------- SERPENTE ----------------
const int SN_C = 15, SN_COLS = 9, SN_ROWS = 13;     // griglia 9x13 da 15 px
const int SN_X0 = (W - SN_COLS * SN_C) / 2, SN_Y0 = GTOP + 2;
#define SN_MAX (SN_COLS * SN_ROWS)
int8_t snX[SN_MAX], snY[SN_MAX]; int snLen = 0, snDir = 0, snNext = 0;   // 0 su, 1 destra, 2 giu', 3 sinistra
int snFoodX = 0, snFoodY = 0; uint32_t snStepAt = 0;
bool snOnBody(int x, int y, int from){ for (int i = from; i < snLen; i++) if (snX[i] == x && snY[i] == y) return true; return false; }
void snFood(){ do { snFoodX = random(SN_COLS); snFoodY = random(SN_ROWS); } while (snOnBody(snFoodX, snFoodY, 0)); }
void snStart(){ snLen = 3; for (int i = 0; i < 3; i++){ snX[i] = SN_COLS / 2; snY[i] = SN_ROWS / 2 + i; } snDir = snNext = 0; snFood(); snStepAt = millis(); }
void snFrame(){
  uint32_t step = max(110, 330 - snLen * 9);   // piu' lungo = piu' veloce
  if (millis() - snStepAt < step) return;
  snStepAt = millis();
  if ((snNext + 2) % 4 != snDir) snDir = snNext;   // niente inversione su se stesso
  int nx = snX[0] + (snDir == 1) - (snDir == 3), ny = snY[0] + (snDir == 2) - (snDir == 0);
  if (nx < 0 || ny < 0 || nx >= SN_COLS || ny >= SN_ROWS || snOnBody(nx, ny, 0)){ gameOver(); return; }
  bool eat = nx == snFoodX && ny == snFoodY;
  if (eat && snLen < SN_MAX) snLen++;
  for (int i = snLen - 1; i > 0; i--){ snX[i] = snX[i - 1]; snY[i] = snY[i - 1]; }
  snX[0] = nx; snY[0] = ny;
  if (eat){ gScore++; M5.Speaker.tone(2400, 30); if (snLen >= SN_MAX){ gameOver(); return; } snFood(); }
}
void snDraw(){
  canvas.drawRect(SN_X0 - 1, SN_Y0 - 1, SN_COLS * SN_C + 2, SN_ROWS * SN_C + 2, COL_LINE);
  canvas.fillRoundRect(SN_X0 + snFoodX * SN_C + 2, SN_Y0 + snFoodY * SN_C + 2, SN_C - 4, SN_C - 4, 4, TFT_RED);
  for (int i = snLen - 1; i >= 0; i--){
    uint16_t c = i == 0 ? TFT_GREEN : (i % 2 ? 0x03E0 : 0x0460);
    canvas.fillRoundRect(SN_X0 + snX[i] * SN_C + 1, SN_Y0 + snY[i] * SN_C + 1, SN_C - 2, SN_C - 2, 3, c);
  }
  int hx = SN_X0 + snX[0] * SN_C + SN_C / 2, hy = SN_Y0 + snY[0] * SN_C + SN_C / 2;   // occhi
  canvas.fillCircle(hx - 3, hy - 2, 2, TFT_WHITE); canvas.fillCircle(hx + 3, hy - 2, 2, TFT_WHITE);
}
// trascinamento: appena il dito si sposta di 14 px, il serpente va in quella direzione
int snTx0 = 0, snTy0 = 0; bool snTouching = false, snSwiped = false;
void snTap(int x, int y);
void gameTouch(bool down, int x, int y){
  if (gameSel != GM_SNAKE || gState != GS_PLAY){ snTouching = false; return; }
  if (down){
    if (!snTouching){ snTouching = true; snSwiped = false; snTx0 = x; snTy0 = y; return; }
    int dx = x - snTx0, dy = y - snTy0;
    if (!snSwiped && (abs(dx) > 14 || abs(dy) > 14)){
      snNext = abs(dx) > abs(dy) ? (dx > 0 ? 1 : 3) : (dy > 0 ? 2 : 0);
      snSwiped = true;
    }
  } else {
    if (snTouching && !snSwiped) snTap(snTx0, snTy0);   // tocco senza trascinare: verso il punto toccato
    snTouching = false;
  }
}
void snTap(int x, int y){   // direzione verso il tocco, rispetto alla testa
  int hx = SN_X0 + snX[0] * SN_C + SN_C / 2, hy = SN_Y0 + snY[0] * SN_C + SN_C / 2;
  int dx = x - hx, dy = y - hy;
  if (snDir == 0 || snDir == 2) snNext = dx >= 0 ? 1 : 3;   // in verticale si gira a destra/sinistra
  else snNext = dy >= 0 ? 2 : 0;                             // in orizzontale su/giu'
}

// ---------------- RIFLESSI ----------------
#define RF_MAX 3
struct { int x, y; uint32_t born, life; bool on; } rf[RF_MAX];
int rfLives = 3; uint32_t rfNextAt = 0; int rfPop = -1; uint32_t rfPopAt = 0;
void rfStart(){ for (auto& c : rf) c.on = false; rfLives = 3; rfNextAt = millis() + 600; rfPop = -1; }
uint32_t rfLife(){ return max(700, 1900 - gScore * 35); }
void rfFrame(){
  uint32_t now = millis();
  if (now >= rfNextAt){
    for (auto& c : rf) if (!c.on){
      c.x = 26 + random(W - 52); c.y = GTOP + 26 + random(H - GTOP - 52); c.born = now; c.life = rfLife(); c.on = true; break;
    }
    rfNextAt = now + max(350, 1100 - gScore * 25) + random(300);
  }
  for (auto& c : rf) if (c.on && now - c.born > c.life){ c.on = false; rfLives--; M5.Speaker.tone(500, 120); if (rfLives <= 0){ gameOver(); return; } }
}
void rfDraw(){
  uint32_t now = millis();
  for (auto& c : rf) if (c.on){
    float f = 1.0f - (now - c.born) / (float)c.life;
    int r = 6 + 16 * f;
    canvas.fillCircle(c.x, c.y, r, f > 0.5f ? TFT_GREEN : f > 0.25f ? TFT_YELLOW : TFT_RED);
    canvas.drawCircle(c.x, c.y, 22, COL_LINE);
  }
  if (rfPop >= 0 && now - rfPopAt < 150) canvas.drawCircle(rf[rfPop].x, rf[rfPop].y, 26, TFT_WHITE);
  for (int i = 0; i < 3; i++){ int x = W - 10 - i * 11; if (i < rfLives) canvas.fillCircle(x, BAR_H + 7, 4, TFT_RED); else canvas.drawCircle(x, BAR_H + 7, 4, COL_LINE); }
}
void rfTap(int x, int y){
  int best = -1, bd = 30 * 30;   // area generosa: tutto il cerchio grande + margine
  for (int i = 0; i < RF_MAX; i++) if (rf[i].on){ int dx = x - rf[i].x, dy = y - rf[i].y, d = dx*dx + dy*dy; if (d < bd){ bd = d; best = i; } }
  if (best >= 0){ rf[best].on = false; gScore++; rfPop = best; rfPopAt = millis(); M5.Speaker.tone(2600, 30); }
}

// ---------------- comune ----------------
void gameReset(){ randomSeed(micros()); gScore = 0; gInit = true; gState = GS_TITLE; }
void gameStart(){
  randomSeed(micros()); gScore = 0; gState = GS_PLAY;
  if (gameSel == GM_MARBLE) mbStart(); else if (gameSel == GM_SNAKE) snStart(); else rfStart();
}
void gameKey2(){ gameSel = (gameSel + 1) % GM_COUNT; gState = GS_TITLE; }
void gameTap(int x, int y){
  if (gState == GS_TITLE){ gameStart(); return; }
  if (gState == GS_OVER){ if (millis() - gOverAt > 700) gameStart(); return; }   // pausa: non riparte per sbaglio
  if (gameSel == GM_REFLEX) rfTap(x, y);   // il serpente si guida con gameTouch (trascinamento)
}
void renderGame(){
  if (!gInit) gameReset();
  if (gState == GS_PLAY){
    if (gameSel == GM_MARBLE) mbFrame(); else if (gameSel == GM_SNAKE) snFrame(); else rfFrame();
  }
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0);
  canvas.setTextDatum(middle_left); canvas.setTextColor(COL_ACCENT, COL_BG);
  canvas.drawString(GAME_NAME[gameSel], 4, BAR_H + 7);
  if (gState != GS_TITLE){
    canvas.setTextDatum(middle_center); canvas.setTextColor(TFT_WHITE, COL_BG);
    canvas.drawString(String(gScore).c_str(), W/2 + 6, BAR_H + 7);
  }
  if (gState == GS_PLAY || gState == GS_OVER){
    if (gameSel == GM_MARBLE) mbDraw(); else if (gameSel == GM_SNAKE) snDraw(); else rfDraw();
  }
  canvas.setTextDatum(middle_center);
  if (gState == GS_TITLE){
    canvas.setTextFont(&fonts::Font4); canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(GAME_NAME[gameSel], W/2, H/2 - 50);
    canvas.setTextFont(&fonts::Font0); canvas.setTextColor(TFT_WHITE, COL_BG);
    canvas.drawString(GAME_HELP[gameSel][0], W/2, H/2 - 20); canvas.drawString(GAME_HELP[gameSel][1], W/2, H/2 - 8);
    canvas.setTextColor(TFT_YELLOW, COL_BG); canvas.drawString(("record: " + String(gRecord[gameSel])).c_str(), W/2, H/2 + 18);
    canvas.setTextColor(TFT_GREEN, COL_BG); canvas.drawString("tocca per giocare", W/2, H/2 + 44);
    canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("KEY2: altro gioco", W/2, H - 14);
  } else if (gState == GS_OVER){
    canvas.fillRoundRect(10, H/2 - 46, W - 20, 92, 8, COL_PANEL); canvas.drawRoundRect(10, H/2 - 46, W - 20, 92, 8, COL_LINE);
    canvas.setTextFont(&fonts::Font2); canvas.setTextColor(TFT_WHITE, COL_PANEL); canvas.drawString("FINE!", W/2, H/2 - 32);
    canvas.setTextFont(&fonts::Font4); canvas.setTextColor(TFT_YELLOW, COL_PANEL); canvas.drawString(String(gScore).c_str(), W/2, H/2 - 6);
    canvas.setTextFont(&fonts::Font0);
    canvas.setTextColor(gNewRecord ? TFT_GREEN : COL_MUTED, COL_PANEL);
    canvas.drawString(gNewRecord ? "NUOVO RECORD!" : ("record: " + String(gRecord[gameSel])).c_str(), W/2, H/2 + 18);
    canvas.setTextColor(COL_MUTED, COL_PANEL); canvas.drawString("tocca: di nuovo", W/2, H/2 + 34);
  }
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}
// ================= PAGINA MOUSE: AIR MOUSE / TOUCHPAD / PRESENTAZIONE =================
// KEY2 = tasto sinistro vero (tenuto = trascina), o "avanti" in presentazione.
// Tocco sulla riga del titolo = vista successiva.
enum { MV_AIR, MV_PAD, MV_SLIDE };
const char* MOUSE_VIEW[] = { "AIR MOUSE", "TOUCHPAD", "PRESENTAZIONE" };
int mouseView = MV_AIR;
const float SENS_V[] = { 280.0f, 500.0f, 850.0f };
const char* SENS_N[] = { "lenta", "media", "veloce" };
int mouseSensIdx = 1;
Preferences mousePrefs;
void mouseLoadPrefs(){ mousePrefs.begin("mouse", true); mouseSensIdx = constrain(mousePrefs.getInt("sens", 1), 0, 2); mouseView = constrain(mousePrefs.getInt("view", 0), 0, 2); mousePrefs.end(); mouseSens = SENS_V[mouseSensIdx]; }
void mouseSavePrefs(){ mousePrefs.begin("mouse", false); mousePrefs.putInt("sens", mouseSensIdx); mousePrefs.putInt("view", mouseView); mousePrefs.end(); }
bool mouseReady(){ return mouseInited && bleConnected; }

// --- pulsanti ---
TBtn mbLock  = { 4,  H - 52, 62, 30, "BLOCCA", 0x4208 };
TBtn mbRight = { 69, H - 52, 62, 30, "DESTRO", 0x2A69 };
TBtn mbPadL  = { 4,  H - 46, 62, 30, "SX", 0x2A69 };
TBtn mbPadR  = { 69, H - 46, 62, 30, "DX", 0x2A69 };
TBtn sbNext  = { 4,  BAR_H + 34, W - 8, 66, "AVANTI", 0x0400 };
TBtn sbPrev  = { 4,  BAR_H + 104, W - 8, 30, "INDIETRO", 0x4208 };
TBtn sbStart = { 4,  BAR_H + 138, 41, 30, "INIZIO", 0x2A69 };
TBtn sbEnd   = { 47, BAR_H + 138, 41, 30, "FINE", 0x2A69 };
TBtn sbBlack = { 90, BAR_H + 138, 41, 30, "NERO", 0x2A69 };
const int PAD_TOP = BAR_H + 30, PAD_BOT = H - 52, PAD_SCROLL_X = W - 22;
uint32_t slideStart = 0;      // inizio presentazione (per il cronometro)
uint32_t mbFlashAt = 0; const TBtn* mbFlash = nullptr;

void mouseBtnClick(uint8_t b){ if (!mouseReady()) return; mouseSend(mBtns | b, 0, 0, 0); delay(25); mouseSend(mBtns, 0, 0, 0); }
void slideKey(uint8_t key){ if (!compKeyboardReady()) return; kbTap(0, key); }
void flashBtn(const TBtn& b){ mbFlash = &b; mbFlashAt = millis(); }
void drawBtnF(const TBtn& b){ drawBtnC(b, (mbFlash == &b && millis() - mbFlashAt < 160) ? (uint16_t)COL_ACCENT : b.col); }

// KEY2: premuto/rilasciato (chiamata a ogni giro col suo stato)
void mouseKey(bool down){
  static bool was = false;
  if (down == was) return;
  was = down;
  if (mouseView == MV_SLIDE){ if (down){ slideKey(0x4F); if (!slideStart) slideStart = millis(); flashBtn(sbNext); } return; }   // freccia destra
  mBtns = down ? (mBtns | 1) : (mBtns & ~1);
  if (mouseReady()) mouseSend(mBtns, 0, 0, 0);
}

// touchpad: trascinamento continuo, tocco breve = click, striscia a destra = rotellina
struct { bool on; int x0, y0, lx, ly; uint32_t t0; bool moved; bool scroll; float acc; } pad = {};
void mouseTouch(bool down, int x, int y){
  if (mouseView != MV_PAD) { pad.on = false; return; }
  if (down){
    if (!pad.on){
      if (y < PAD_TOP || y >= PAD_BOT){ return; }   // i pulsanti li gestisce il tocco normale
      pad = {}; pad.on = true; pad.x0 = pad.lx = x; pad.y0 = pad.ly = y; pad.t0 = millis(); pad.scroll = x >= PAD_SCROLL_X; return;
    }
    int dx = x - pad.lx, dy = y - pad.ly; pad.lx = x; pad.ly = y;
    if (abs(x - pad.x0) > 6 || abs(y - pad.y0) > 6) pad.moved = true;
    if (!mouseReady()) return;
    if (pad.scroll){
      pad.acc += -dy / 6.0f;                               // ~6 px per scatto della rotellina
      int w = (int)pad.acc; pad.acc -= w;
      if (w) mouseSend(mBtns, 0, 0, constrain(w, -10, 10));
    } else if (dx || dy){
      float sp = sqrtf(dx * dx + dy * dy);
      float g = (1.6f + sp * 0.35f) * (mouseSensIdx + 1) * 0.6f;   // accelerazione: veloce = va piu' lontano
      mouseSend(mBtns, constrain((int)(dx * g), -120, 120), constrain((int)(dy * g), -120, 120), 0);
    }
  } else if (pad.on){
    if (!pad.moved && !pad.scroll && millis() - pad.t0 < 250) mouseBtnClick(1);   // tocco breve = click
    pad.on = false;
  }
}

void mouseTap(int x, int y){
  if (y < BAR_H + 18){   // riga del titolo: vista successiva
    mouseView = (mouseView + 1) % 3; mouseSavePrefs();
    if (mouseView == MV_AIR) mouseCalibrate();
    return;
  }
  if (mouseView == MV_AIR){
    if (hit(mbLock, x, y)){ mouseHold = !mouseHold; if (!mouseHold) mouseCalibrate(); flashBtn(mbLock); }
    else if (hit(mbRight, x, y)){ mouseBtnClick(2); flashBtn(mbRight); }
    else if (y >= H - 92 && y < H - 58){ mouseSensIdx = constrain(x * 3 / W, 0, 2); mouseSens = SENS_V[mouseSensIdx]; mouseSavePrefs(); }
  } else if (mouseView == MV_PAD){
    if (y >= PAD_BOT){ if (x < W/2){ mouseBtnClick(1); flashBtn(mbPadL); } else { mouseBtnClick(2); flashBtn(mbPadR); } }
  } else {
    if (hit(sbNext, x, y)){ slideKey(0x4F); if (!slideStart) slideStart = millis(); flashBtn(sbNext); }   // freccia destra
    else if (hit(sbPrev, x, y)){ slideKey(0x50); flashBtn(sbPrev); }                                     // freccia sinistra
    else if (hit(sbStart, x, y)){ slideKey(0x3E); slideStart = millis(); flashBtn(sbStart); }           // F5
    else if (hit(sbEnd, x, y)){ slideKey(0x29); flashBtn(sbEnd); }                                       // Esc
    else if (hit(sbBlack, x, y)){ slideKey(0x05); flashBtn(sbBlack); }                                   // B = schermo nero
    else if (y > BAR_H + 174){ slideStart = 0; }                                                          // tocco sul tempo = azzera
  }
}

void renderMouse(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  char t[32]; snprintf(t, sizeof(t), "%s  %d/3 >", MOUSE_VIEW[mouseView], mouseView + 1);
  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(t, W/2, BAR_H + 8);
  bool conn = mouseReady();
  canvas.setTextColor(conn ? TFT_GREEN : TFT_ORANGE, COL_BG);
  canvas.drawString(conn ? "collegato al PC" : "associa il Nesso al PC", W/2, BAR_H + 20);

  if (mouseView == MV_AIR){
    int cx = W/2, cy = BAR_H + 74, R = 40;
    canvas.drawCircle(cx, cy, R, TFT_DARKGREY);
    canvas.drawLine(cx - R, cy, cx + R, cy, 0x3186); canvas.drawLine(cx, cy - R, cx, cy + R, 0x3186);
    int px = cx + (int)constrain(sAX / MOUSE_MAXTILT * R, -R, R);
    int py = cy - (int)constrain(sAY / MOUSE_MAXTILT * R, -R, R);
    float dd = sqrtf(sAX * sAX + sAY * sAY);
    uint16_t bc = mouseHold ? TFT_RED : (dd < MOUSE_DEAD ? TFT_DARKGREY : TFT_CYAN);
    canvas.fillCircle(px, py, 8, bc); canvas.drawCircle(px, py, 8, TFT_WHITE);
    if (mBtns & 1){ canvas.setTextColor(TFT_YELLOW, COL_BG); canvas.drawString("trascino", cx, cy + R + 8); }
    for (int i = 0; i < 3; i++){   // sensibilita'
      TBtn s = { 4 + i * 44, H - 90, 40, 26, SENS_N[i], i == mouseSensIdx ? (uint16_t)0x0A69 : (uint16_t)COL_PANEL };
      drawBtn(s);
    }
    mbLock.lbl = mouseHold ? "SBLOCCA" : "BLOCCA";
    drawBtnF(mbLock); drawBtnF(mbRight);
    canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("KEY2: click e trascina", W/2, H - 12);
  } else if (mouseView == MV_PAD){
    canvas.fillRoundRect(4, PAD_TOP, PAD_SCROLL_X - 8, PAD_BOT - PAD_TOP - 4, 6, COL_PANEL);
    canvas.fillRoundRect(PAD_SCROLL_X, PAD_TOP, W - PAD_SCROLL_X - 4, PAD_BOT - PAD_TOP - 4, 6, 0x2124);
    for (int y = PAD_TOP + 14; y < PAD_BOT - 14; y += 14) canvas.drawFastHLine(PAD_SCROLL_X + 4, y, W - PAD_SCROLL_X - 12, COL_LINE);
    canvas.setTextColor(COL_MUTED, COL_PANEL);
    canvas.drawString("trascina = muovi", (PAD_SCROLL_X) / 2, (PAD_TOP + PAD_BOT) / 2 - 6);
    canvas.drawString("tocco = click", (PAD_SCROLL_X) / 2, (PAD_TOP + PAD_BOT) / 2 + 6);
    if (pad.on && !pad.scroll) canvas.fillCircle(pad.lx, pad.ly, 6, COL_ACCENT);
    drawBtnF(mbPadL); drawBtnF(mbPadR);
    canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("a destra: rotellina", W/2, H - 8);
  } else {
    drawBtnF(sbNext);
    canvas.fillTriangle(W/2 + 30, BAR_H + 58, W/2 + 30, BAR_H + 76, W/2 + 44, BAR_H + 67, TFT_WHITE);
    drawBtnF(sbPrev); drawBtnF(sbStart); drawBtnF(sbEnd); drawBtnF(sbBlack);
    uint32_t e = slideStart ? millis() - slideStart : 0;
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(&fonts::Font4); canvas.setTextColor(slideStart ? TFT_WHITE : COL_LINE, COL_BG);
    char b[12]; snprintf(b, sizeof(b), "%02lu:%02lu", (unsigned long)(e / 60000), (unsigned long)((e / 1000) % 60));
    canvas.drawString(b, W/2, BAR_H + 186);
    canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("KEY2 = avanti", W/2, H - 8);
  }
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}
// ---- pagina GPS: 7 viste (KEY2), vedi GV_* ----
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
  int q = gpsQual();   // sotto FIX 3D: tipo di correzione (DGPS/SBAS = EGNOS attivo)
  if (q >= 0){ canvas.setTextColor(q == 2 || q == 4 ? TFT_GREEN : q == 6 ? TFT_ORANGE : COL_MUTED, COL_BG); canvas.drawString(gpsQualName(q), W/2, y0+46); }
  char b[24]; int y = y0+56;
  satPrune();
  snprintf(b, sizeof(b), "%d/%d/%d", satUsedCount(), satHeardCount(), gSatN); gpsRow(y, "Usati/ricev./tot", b); y += 15;
  snprintf(b, sizeof(b), "%s", gps.hdop.isValid()?String(gps.hdop.hdop(),1).c_str():"---");
  float hd = gps.hdop.isValid() ? gps.hdop.hdop() : 99;
  gpsRow(y, "HDOP", b, hd < 2 ? TFT_GREEN : hd < 5 ? TFT_YELLOW : TFT_ORANGE); y += 15;
  float pd=gpsPdop(), vd=gpsVdop();
  snprintf(b, sizeof(b), "%s/%s", pd>=0?String(pd,1).c_str():"---", vd>=0?String(vd,1).c_str():"---");
  gpsRow(y, "PDOP/VDOP", b); y += 15;   // una riga sola: sotto devono starci FW modulo e costellazioni
  gpsRow(y, "Antenna", gpsAnt, !strcmp(gpsAnt, "OK") ? TFT_GREEN : !strcmp(gpsAnt, "?") ? COL_MUTED : TFT_RED); y += 15;
  if (gpsTtff) snprintf(b, sizeof(b), "%lus", (unsigned long)((gpsTtff + 999) / 1000)); else snprintf(b, sizeof(b), "--- (%lus)", (unsigned long)((millis() - gpsT0) / 1000));
  gpsRow(y, "1o fix", b); y += 15;
  // quanti satelliti per costellazione
  if (gpsSw[0]){ const char* v = strrchr(gpsSw, ','); gpsRow(y, "FW modulo", v ? v + 1 : gpsSw, COL_MUTED); y += 15; }
  // satelliti per costellazione in una riga: "GPS/GLO/BDS  11/1/2"
  static const char* AB[5] = { "GPS", "GLO", "GAL", "BDS", "SBS" };
  int cnt[5] = {0,0,0,0,0}; for (int i = 0; i < gSatN; i++) cnt[gSats[i].sys]++;
  char lb[24] = "", vb[24] = "";
  for (int s = 0; s < 5; s++) if (cnt[s]){
    if (lb[0]){ strlcat(lb, "/", sizeof(lb)); strlcat(vb, "/", sizeof(vb)); }
    strlcat(lb, AB[s], sizeof(lb)); snprintf(b, sizeof(b), "%d", cnt[s]); strlcat(vb, b, sizeof(vb));
  }
  if (lb[0] && y < H-50){ gpsRow(y, lb, vb); y += 15; }
  if (y < H-50){
    snprintf(b, sizeof(b), "%lu/%lu", (unsigned long)gps.passedChecksum(), (unsigned long)gps.failedChecksum());
    gpsRow(y, "Frasi ok/err", b, COL_MUTED);
  }
}

// simbolo per costellazione: GPS cerchio, GLONASS quadrato, Galileo rombo, BeiDou triangolo, altro croce
void satMark(int x, int y, int sys, uint16_t c, bool fill){
  const int r = 4;
  switch (sys){
    case 0: if (fill) canvas.fillCircle(x, y, r, c); else canvas.drawCircle(x, y, r, c); break;
    case 1: if (fill) canvas.fillRect(x-r+1, y-r+1, 2*r-1, 2*r-1, c); else canvas.drawRect(x-r+1, y-r+1, 2*r-1, 2*r-1, c); break;
    case 2: if (fill){ canvas.fillTriangle(x, y-r-1, x-r-1, y, x+r+1, y, c); canvas.fillTriangle(x, y+r+1, x-r-1, y, x+r+1, y, c); }
            else { canvas.drawLine(x, y-r-1, x+r+1, y, c); canvas.drawLine(x+r+1, y, x, y+r+1, c); canvas.drawLine(x, y+r+1, x-r-1, y, c); canvas.drawLine(x-r-1, y, x, y-r-1, c); } break;
    case 3: if (fill) canvas.fillTriangle(x, y-r-1, x-r-1, y+r, x+r+1, y+r, c); else canvas.drawTriangle(x, y-r-1, x-r-1, y+r, x+r+1, y+r, c); break;
    default: canvas.drawLine(x-r, y-r, x+r, y+r, c); canvas.drawLine(x-r, y+r, x+r, y-r, c); break;
  }
}
bool gpsSkyLegend = false;   // vista CIELO: doppio tocco mostra/nasconde la legenda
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
    if (s.snr <= 0) canvas.fillCircle(x, y, 1, COL_MUTED);                  // solo previsto (almanacco): nessun segnale
    else satMark(x, y, s.sys, c, satUsed(s.sys, s.prn));
  }
  // in alto a sinistra, in grigio: ricevuti ma senza elevazione/azimut (effemeridi non ancora scaricate)
  int nopos[5] = {0,0,0,0,0};
  for (int i = 0; i < gSatN; i++) if (gSats[i].snr > 0 && (gSats[i].el < 0 || gSats[i].az < 0)) nopos[gSats[i].sys]++;
  canvas.setTextDatum(middle_left); canvas.setTextColor(COL_MUTED, COL_BG);
  for (int s = 0, ly = y0 + 4; s < 5; s++) if (nopos[s]){
    satMark(5, ly, s, COL_MUTED, false); canvas.drawString(String(nopos[s]), 11, ly); ly += 10;
  }
  canvas.setTextDatum(middle_center);
  char b[28]; snprintf(b, sizeof(b), "usati %d  ricevuti %d/%d", satUsedCount(), satHeardCount(), gSatN);
  canvas.setTextColor(TFT_WHITE, COL_BG); canvas.drawString(b, W/2, cy+R+10);
  // barre del segnale, dal piu' forte
  int idx[MAX_SATS]; for (int i = 0; i < gSatN; i++) idx[i] = i;
  for (int i = 0; i < gSatN; i++) for (int j = i+1; j < gSatN; j++) if (gSats[idx[j]].snr > gSats[idx[i]].snr){ int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
  const int NB = 12, bw = (W - 8) / NB, by = H - 34, bh = by - (cy + R + 20);
  for (int k = 0; k < NB && k < gSatN; k++){
    GSat& s = gSats[idx[k]];
    if (s.snr <= 0) break;   // ordinati per segnale: da qui in poi solo previsti
    int h = s.snr > 0 ? constrain(s.snr, 0, 50) * bh / 50 : 2;
    int x = 4 + k * bw;
    if (satUsed(s.sys, s.prn)) canvas.fillRect(x, by - h, bw - 2, h, snrColor(s.snr));
    else canvas.drawRect(x, by - h, bw - 2, h, snrColor(s.snr));
  }
  canvas.drawFastHLine(4, by, W - 8, COL_LINE);
  if (gpsSkyLegend){
    const int lx = 4, ly = cy - R - 4, lw = W - 8, lh = 5 * 13 + 4 * 11 + 8;
    canvas.fillRoundRect(lx, ly, lw, lh, 4, COL_BG); canvas.drawRoundRect(lx, ly, lw, lh, 4, COL_ACCENT);
    canvas.setTextDatum(middle_left);
    int y = ly + 10;
    for (int s = 0; s < 5; s++, y += 13){
      satMark(lx + 12, y, s, SYS_COL[s], true);
      canvas.setTextColor(SYS_COL[s], COL_BG); canvas.drawString(SYS_NAME[s], lx + 24, y);
    }
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("pieno = usato nel fix", lx + 6, y); y += 11;
    canvas.drawString("vuoto = solo ricevuto", lx + 6, y); y += 11;
    canvas.drawString("colore = segnale", lx + 6, y); y += 11;
    canvas.drawString("grigio sx = senza pos.", lx + 6, y);
    canvas.setTextDatum(middle_center);
  }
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

// ---- vista REGISTRA: traccia GPX ----
TBtn trkBtn = { 12, 138, W-24, 34, "", 0 };
const TBtn trkDelBtn = { 12, 182, W-24, 22, "CANCELLA", TFT_ORANGE };
void renderGpsRec(int y0){
  canvas.setTextDatum(middle_center);
  if (trkOn && millis() / 500 % 2) canvas.fillCircle(W/2, y0 + 14, 8, TFT_RED);
  else canvas.drawCircle(W/2, y0 + 14, 8, trkOn ? TFT_RED : COL_LINE);
  uint32_t s = trkT1 - trkT0;
  char b[24]; snprintf(b, sizeof(b), "%lu:%02lu:%02lu", (unsigned long)(s/3600), (unsigned long)(s/60%60), (unsigned long)(s%60));
  canvas.setTextFont(&fonts::Font4); canvas.setTextColor(trkN ? TFT_WHITE : COL_LINE, COL_BG);
  canvas.drawString(b, W/2, y0 + 44);
  canvas.setTextFont(&fonts::Font0);
  snprintf(b, sizeof(b), "%lu", (unsigned long)trkN); gpsRow(y0 + 66, "Punti", b);
  bool fix = gps.location.isValid() && gps.location.age() < 2500;
  gpsRow(y0 + 80, "GPS", fix ? "fix" : "in attesa", fix ? TFT_GREEN : TFT_ORANGE);
  trkBtn.lbl = trkOn ? "FERMA" : "REGISTRA"; trkBtn.col = trkOn ? TFT_RED : TFT_GREEN;
  drawBtn(trkBtn);
  if (trkN && !trkOn) drawBtn(trkDelBtn);
}
void trkTap(int x, int y){
  static bool armDel = false;   // quale dei due pulsanti aspetta la conferma
  bool del = trkN && !trkOn && hit(trkDelBtn, x, y);
  if (!del && !hit(trkBtn, x, y)) return;
  if (trkOn){ trkOn = false; gpsSyncState = trkN ? "traccia salvata" : "nessun punto"; M5.Speaker.tone(1800, 80); return; }
  if (trkN && !(gpsArmAt && armDel == del && millis() - gpsArmAt < 2000)){ gpsArmAt = millis(); armDel = del; gpsSyncState = "tocca ancora: cancella"; return; }
  gpsArmAt = 0;
  if (del){ gpsSyncState = trkClear() ? "traccia cancellata" : "errore di memoria"; M5.Speaker.tone(1800, 80); return; }
  if (trkStart()){ gpsSyncState = ""; M5.Speaker.tone(2600, 60); } else gpsSyncState = "errore di memoria";
}

// ---- vista COMUNE: in che comune sono ----
// Il nome arriva dal telefono (app collegata: geocoder di Android, niente WiFi)
// oppure, senza app, dal WiFi del Nesso con Nominatim (OpenStreetMap, zoom 10 =
// confine comunale). Si aggiorna quando ti sposti di 400 m, al massimo 1 volta al minuto.
String   plName = "", plProv = "", plReg = "", plSrc = "", plState = "", plPrev = "";
double   plLat = 0, plLon = 0;
uint32_t plAt = 0, plTriedAt = 0, plAskAt = 0, plNewAt = 0;
bool     plBusy = false, plForce = false;

// i font interni non hanno le lettere accentate: "Forlì" -> "Forli'", "Cantù" -> "Cantu'"
String asciiIt(const String& s){
  static const char* base = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  String o; o.reserve(s.length());
  for (size_t i = 0; i < s.length(); i++){
    uint8_t c = s[i];
    if (c < 0x80){ o += (char)c; continue; }
    if (c == 0xC3 && i + 1 < s.length()){
      uint8_t d = (uint8_t)s[++i];
      if (d >= 0x80 && d <= 0xBF){
        o += base[d - 0x80];
        uint8_t l = d >= 0xA0 ? d - 0x20 : d;   // grave/acuto -> apostrofo, all'italiana
        if (l == 0x80 || l == 0x81 || l == 0x88 || l == 0x89 || l == 0x8C || l == 0x8D || l == 0x92 || l == 0x93 || l == 0x99 || l == 0x9A) o += '\'';
      }
      continue;
    }
    if (c == 0xE2 && i + 2 < s.length() && (uint8_t)s[i+1] == 0x80 && (uint8_t)s[i+2] == 0x99){ o += '\''; i += 2; continue; }   // apostrofo tipografico
    while (i + 1 < s.length() && ((uint8_t)s[i+1] & 0xC0) == 0x80) i++;   // altri caratteri: salto
  }
  return o;
}
void placeSet(const String& name, const String& prov, const String& reg, double la, double lo, const char* src){
  String n = asciiIt(name);
  if (plName.length() && n != plName){ plPrev = plName; plNewAt = millis(); M5.Speaker.tone(2200, 70); }   // cambio comune
  plName = n; plProv = asciiIt(prov); plReg = asciiIt(reg);
  plLat = la; plLon = lo; plAt = millis(); plSrc = src; plState = ""; plAskAt = 0;
}
bool appListening();   // l'app ascolta gli eventi? (definita dopo il servizio BLE)

bool placeFetchWifi(double la, double lo){
  if (gWifiSsid.length() == 0){ plState = "senza app serve il WiFi"; return false; }
  plBusy = true; plState = "connessione WiFi..."; render();
  wifiScanWait();
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF); delay(150);
  WiFi.mode(WIFI_STA); delay(150);
  WiFi.begin(gWifiSsid.c_str(), gWifiPass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000){ delay(200); handleGpsRx(); }
  bool ok = false;
  if (WiFi.status() != WL_CONNECTED) plState = "WiFi non collegato";
  else {
    plState = "cerco il comune..."; render();
    WiFiClientSecure client; client.setInsecure();
    HTTPClient http;
    char url[200];
    snprintf(url, sizeof(url), "https://nominatim.openstreetmap.org/reverse?format=jsonv2&zoom=10&addressdetails=1&accept-language=it&lat=%.5f&lon=%.5f", la, lo);
    if (http.begin(client, url)){
      http.setUserAgent(String("NessoN1/") + FW_VERSION);
      http.setTimeout(10000);
      int code = http.GET();
      if (code == 200){
        JsonDocument doc;
        if (!deserializeJson(doc, http.getString())){
          JsonObject a = doc["address"];
          String name = doc["name"] | "";
          if (!name.length()) name = String(a["city"] | "");
          if (!name.length()) name = String(a["town"] | "");
          if (!name.length()) name = String(a["village"] | "");
          if (!name.length()) name = String(a["municipality"] | "");
          String iso = a["ISO3166-2-lvl6"] | "";       // "IT-TV" -> TV
          String prov = iso.startsWith("IT-") ? iso.substring(3) : String(a["county"] | "");
          if (name.length()){ placeSet(name, prov, String(a["state"] | ""), la, lo, "WiFi"); ok = true; }
          else plState = "qui non c'e' un comune";
        } else plState = "risposta non valida";
      } else plState = "errore Nominatim " + String(code);
      http.end();
    }
  }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  plBusy = false;
  return ok;
}

// chiamata dal loop: aggiorna solo con la vista COMUNE aperta e lo schermo acceso
// ---- comuni senza internet: confini ISTAT nella partizione dati "ffat" ----
// tools/make_comuni.py crea comuni.bin (7.900 comuni, ~1.2 MB), scritto a 0x610000.
// La partizione e' mappata in memoria: niente file system, si legge come un array.
const uint8_t* cmnData = nullptr;
uint32_t cmnN = 0, cmnIdx = 0;
double   cmnSx = 0, cmnSy = 0, cmnTx = 0, cmnTy = 0;
bool     cmnTried = false;
float    plNearM = 0;          // 0 = dentro il comune; >0 = fuori, a questa distanza dal confine
esp_partition_mmap_handle_t cmnHandle;

static inline uint32_t cmnU32(uint32_t o){ uint32_t v; memcpy(&v, cmnData + o, 4); return v; }
static inline int32_t  cmnI32(uint32_t o){ int32_t v;  memcpy(&v, cmnData + o, 4); return v; }
static inline int16_t  cmnI16(uint32_t o){ int16_t v;  memcpy(&v, cmnData + o, 2); return v; }
static inline uint16_t cmnU16(uint32_t o){ uint16_t v; memcpy(&v, cmnData + o, 2); return v; }

bool comuniOpen(){
  if (cmnTried) return cmnData != nullptr;
  cmnTried = true;
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "ffat");
  if (!p) return false;
  uint8_t h[64];
  if (esp_partition_read(p, 0, h, sizeof(h)) != ESP_OK || memcmp(h, "CMN1", 4) != 0) return false;
  uint32_t total; memcpy(&total, h + 20, 4);
  if (total < 64 || total > p->size) return false;
  const void* ptr = nullptr;
  if (esp_partition_mmap(p, 0, total, ESP_PARTITION_MMAP_DATA, &ptr, &cmnHandle) != ESP_OK) return false;
  cmnData = (const uint8_t*)ptr;
  memcpy(&cmnN, h + 8, 4); memcpy(&cmnIdx, h + 12, 4);
  memcpy(&cmnSx, h + 24, 8); memcpy(&cmnSy, h + 32, 8); memcpy(&cmnTx, h + 40, 8); memcpy(&cmnTy, h + 48, 8);
  return true;
}

// pari/dispari su tutti gli anelli (buchi e isole compresi); se dist != null calcola anche
// la distanza minima dai lati, in metri (mx/my = metri per unita' quantizzata)
bool cmnInside(uint32_t go, double px, double py, double mx, double my, float* dist){
  bool in = false; double best = 1e18;
  uint16_t nr = cmnU16(go); uint32_t o = go + 2;
  for (uint16_t r = 0; r < nr; r++){
    uint16_t np = cmnU16(o);
    int32_t x = cmnI32(o + 2), y = cmnI32(o + 6);
    int32_t x0 = x, y0 = y;
    o += 10;
    for (uint16_t k = 0; k < np; k++){
      int32_t nx, ny;
      if (k + 1 < np){ nx = x + cmnI16(o); ny = y + cmnI16(o + 2); o += 4; }
      else { nx = x0; ny = y0; }                 // lato di chiusura
      if ((y > py) != (ny > py) && px < (double)(nx - x) * (py - y) / (double)(ny - y) + x) in = !in;
      if (dist){
        double ax = (x - px) * mx, ay = (y - py) * my, bx = (nx - px) * mx, by = (ny - py) * my;
        double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
        double t = l2 > 0 ? -(ax * dx + ay * dy) / l2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
        double ex = ax + t * dx, ey = ay + t * dy, d2 = ex * ex + ey * ey;
        if (d2 < best) best = d2;
      }
      x = nx; y = ny;
    }
  }
  if (dist) *dist = sqrt(best);
  return in;
}

// trova il comune; se sei appena fuori da tutti (mare, lago, confine di stato) prende il
// piu' vicino entro 3 km. Ritorna false se non c'e' niente (estero o dati assenti).
bool comuniLookup(double la, double lo){
  if (!comuniOpen()) return false;
  double px = (lo - cmnTx) / cmnSx, py = (la - cmnTy) / cmnSy;
  double mx = cmnSx * 111320.0 * cos(la * DEG_TO_RAD), my = cmnSy * 110574.0;
  double mgx = 3000.0 / mx, mgy = 3000.0 / my;     // margine di 3 km per il "vicino a"
  int32_t bestI = -1; float bestD = 1e9;
  for (uint32_t i = 0; i < cmnN; i++){
    uint32_t e = cmnIdx + i * 24;
    double x0 = cmnI32(e), y0 = cmnI32(e + 4), x1 = cmnI32(e + 8), y1 = cmnI32(e + 12);
    if (px < x0 - mgx || px > x1 + mgx || py < y0 - mgy || py > y1 + mgy) continue;
    bool inBox = px >= x0 && px <= x1 && py >= y0 && py <= y1;
    float d = 1e9;
    if (inBox && cmnInside(cmnU32(e + 16), px, py, mx, my, nullptr)){ bestI = i; bestD = 0; break; }
    cmnInside(cmnU32(e + 16), px, py, mx, my, &d);
    if (d < bestD){ bestD = d; bestI = i; }
    if ((i & 255) == 0) yield();
  }
  if (bestI < 0 || bestD > 3000) return false;
  const char* nm = (const char*)cmnData + cmnU32(cmnIdx + bestI * 24 + 20);
  const char* pv = nm + strlen(nm) + 1;
  const char* rg = pv + strlen(pv) + 1;
  plNearM = bestD;
  placeSet(String(nm), String(pv), String(rg), la, lo, "mappa");
  return true;
}

void placePoll(){
  if (page != PG_GPS || gpsView != GV_PLACE || !screenOn || plBusy || !gps.location.isValid()) return;
  double la = gps.location.lat(), lo = gps.location.lng();
  if (comuniOpen() && !plAskAt){                  // prima la mappa nel Nesso: ogni 2 s, senza rete
    static uint32_t lastMap = 0;
    if (!plForce && millis() - lastMap < 2000) return;
    lastMap = millis();
    if (comuniLookup(la, lo)){ plForce = false; return; }
    if (plSrc == "mappa"){ plName = ""; plSrc = ""; }   // uscito dall'Italia: chiedo in rete
  }
  if (plAskAt){                                   // ho chiesto al telefono: aspetto 6 s
    if (millis() - plAskAt < 6000) return;
    plAskAt = 0; placeFetchWifi(la, lo); return;   // nessuna risposta: provo col WiFi
  }
  bool moved = !plName.length() || TinyGPSPlus::distanceBetween(la, lo, plLat, plLon) > 400;
  if (!plForce && (!moved || (plTriedAt && millis() - plTriedAt < 60000))) return;
  plForce = false; plTriedAt = millis();
  if (appListening()){
    plAskAt = millis(); plState = "chiedo al telefono...";
    appEvt("place?\t" + String(la, 5) + "\t" + String(lo, 5));
  } else placeFetchWifi(la, lo);
}

// testo centrato su piu' righe, andando a capo sugli spazi; ritorna la y dopo l'ultima riga
int drawWrapped(const String& s, int y, int lineH, int maxW){
  String line = "", word = "";
  String rest = s + " ";
  for (size_t i = 0; i < rest.length(); i++){
    char c = rest[i];
    if (c != ' '){ word += c; continue; }
    String test = line.length() ? line + " " + word : word;
    if (line.length() && canvas.textWidth(test) > maxW){ canvas.drawString(line, W/2, y); y += lineH; line = word; }
    else line = test;
    word = "";
  }
  if (line.length()){ canvas.drawString(line, W/2, y); y += lineH; }
  return y;
}

void renderGpsPlace(int y0){
  canvas.setTextDatum(middle_center);
  if (!plName.length()){
    canvas.setTextFont(&fonts::Font2);
    canvas.setTextColor(TFT_WHITE, COL_BG);
    canvas.drawString(gps.location.isValid() ? "Cerco il comune" : "In attesa del fix", W/2, y0 + 40);
    canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG);
    if (comuniOpen()){ canvas.drawString("mappa dei comuni", W/2, y0 + 66); canvas.drawString("caricata", W/2, y0 + 78); }
    else { canvas.drawString("mappa comuni assente:", W/2, y0 + 66); canvas.drawString("uso telefono o WiFi", W/2, y0 + 78); }
    if (plState.length()){ canvas.setTextColor(plBusy || plAskAt ? TFT_YELLOW : TFT_ORANGE, COL_BG); canvas.drawString(plState, W/2, y0 + 100); }
    return;
  }
  bool fresh = plNewAt && millis() - plNewAt < 15000;
  canvas.setTextFont(&fonts::Font0);
  canvas.setTextColor(fresh ? TFT_GREEN : COL_MUTED, COL_BG);
  canvas.drawString(fresh ? "BENVENUTO A" : (plSrc == "mappa" && plNearM > 0) ? "VICINO A" : "SEI A", W/2, y0 + 10);
  canvas.setTextFont(&fonts::Font4);
  if (canvas.textWidth(plName) > (W - 6) * 3) canvas.setTextFont(&fonts::Font2);   // nomi lunghissimi
  int lh = canvas.fontHeight() + 2;
  canvas.setTextColor(fresh ? TFT_GREEN : TFT_WHITE, COL_BG);
  int y = drawWrapped(plName, y0 + 22 + lh / 2, lh, W - 6);
  canvas.setTextFont(&fonts::Font2); canvas.setTextColor(COL_ACCENT, COL_BG);
  if (plProv.length()){ String p = plProv.length() <= 2 ? "(" + plProv + ")" : plProv; canvas.drawString(p, W/2, y + 4); y += 18; }
  canvas.setTextFont(&fonts::Font0); canvas.setTextColor(COL_MUTED, COL_BG);
  if (plReg.length()){ canvas.drawString(plReg, W/2, y + 4); y += 14; }
  y = max(y + 10, y0 + 122);
  uint32_t m = (millis() - plAt) / 60000;
  String age = m == 0 ? String("adesso") : String(m) + " min fa";
  if (plSrc == "mappa"){
    String src = plNearM > 0 ? String("a ") + String((int)plNearM) + " m dal confine" : String("mappa nel Nesso");
    canvas.drawString(src, W/2, y);
  } else canvas.drawString("da " + plSrc + ", " + age, W/2, y);
  y += 12;
  if (fresh && plPrev.length()){ canvas.drawString("prima: " + plPrev, W/2, y); y += 12; }
  if (plState.length()){ canvas.setTextColor(plBusy || plAskAt ? TFT_YELLOW : TFT_ORANGE, COL_BG); canvas.drawString(plState, W/2, y); }
}

// diagnostica via seriale (#gps): stato del GPS, della vista COMUNE e del loop
uint32_t loopMaxMs = 0, loopMaxAt = 0, loopCount = 0;
void gpsDiag(){
  Serial.printf("GPS page=%d view=%d scr=%d ready=%d chars=%lu lastchar=%lums ok=%d fix=%d\n", page, gpsView, screenOn, gpsReady,
    (unsigned long)gpsCharCount, (unsigned long)(millis() - gpsLastChar), gps.location.isValid(), gpsFixType());
  Serial.printf("GPS loc age=%lu lat=%.5f lon=%.5f sats=%d kmh=%.1f hdop=%.1f time=%02d:%02d:%02d tage=%lu pass=%lu fail=%lu\n",
    (unsigned long)gps.location.age(), gps.location.lat(), gps.location.lng(), (int)gps.satellites.value(), gps.speed.kmph(),
    gps.hdop.hdop(), gps.time.hour(), gps.time.minute(), gps.time.second(), (unsigned long)gps.time.age(),
    (unsigned long)gps.passedChecksum(), (unsigned long)gps.failedChecksum());
  Serial.printf("PLACE name=%s src=%s state=%s busy=%d ask=%lu tried=%lus fa app=%d ble=%d usb=%d\n", plName.c_str(), plSrc.c_str(), plState.c_str(),
    plBusy, (unsigned long)plAskAt, (unsigned long)(plTriedAt ? (millis() - plTriedAt) / 1000 : 0), appListening(), bleConnected, gUsb);
  satPrune();   // senza pagina GPS/app aperta nessuno toglie i satelliti spariti: le statistiche sarebbero vecchie
  int snrMax, n30, nSig; satSnrStats(snrMax, n30, nSig);
  Serial.printf("RF ant=%s snrMax=%d sat>=30dB=%d conSegnale=%d ttff=%lus (da %lus)\n", gpsAnt, snrMax, n30, nSig,
    (unsigned long)((gpsTtff + 999) / 1000), (unsigned long)((millis() - gpsT0) / 1000));
  Serial.printf("AID %s last=%d %.5f %.5f risposta=%s\n", gpsAidState, lastOk, lastLat, lastLon, casicLast);
  int cnt[5] = {0,0,0,0,0}; for (int i = 0; i < gSatN; i++) cnt[gSats[i].sys]++;
  Serial.printf("MOD sw=%s ic=%s sat GPS=%d GLO=%d GAL=%d BDS=%d SBAS/altri=%d pdop=%.1f vdop=%.1f fix=%s\n", gpsSw[0] ? gpsSw : "?", gpsIc[0] ? gpsIc : "?",
    cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], gpsPdop(), gpsVdop(), gpsQualName(gpsQual()));
  static uint32_t dC = 0, dT = 0;
  uint32_t bps = dT ? (uint32_t)((gpsCharCount - dC) * 1000ULL / max(1UL, millis() - dT)) : 0;
  dC = gpsCharCount; dT = millis();
  Serial.printf("UART baud=%lu byte/s=%lu (max ~%lu) tentativi115k=%d\n", (unsigned long)gpsBaud, (unsigned long)bps, (unsigned long)(gpsBaud / 10), gpsHiTries);
  Serial.printf("LOOP count=%lu max=%lums (%lus fa) heap=%u up=%lus\n", (unsigned long)loopCount, (unsigned long)loopMaxMs,
    (unsigned long)((millis() - loopMaxAt) / 1000), (unsigned)ESP.getFreeHeap(), (unsigned long)(millis() / 1000));
  loopMaxMs = 0;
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
    case GV_PLACE: renderGpsPlace(y0); break;
    case GV_TRIP: renderGpsTrip(y0); break;
    case GV_HOME: renderGpsHome(y0); break;
    case GV_REC:  renderGpsRec(y0);  break;
  }
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  if (gpsArmAt && millis() - gpsArmAt > 2000){ gpsArmAt = 0; gpsSyncState = ""; }
  if (gpsSyncState[0]){
    canvas.setTextColor(gpsArmAt ? TFT_YELLOW : COL_ACCENT, COL_BG);
    canvas.drawString(gpsSyncState, W/2, H-26);
  }
  const char* hint = gpsView == GV_TRIP ? "2 tocchi: azzera" :
                     gpsView == GV_HOME ? (wptOk ? "2 tocchi: nuovo punto" : "2 tocchi: salva punto") :
                     gpsView == GV_SKY  ? "KEY2: vista dopo" :
                     gpsView == GV_REC  ? (trkN && !trkOn ? "GPX: dall'app" : "") :
                     gpsView == GV_PLACE ? "tocco: aggiorna ora" :
                     gpsView == GV_STAT ? "2 tocchi: riavvia GPS" : "tocco: ora dal GPS";
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString(hint, W/2, H-12);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0,0);
}

void gpsTap(int x, int y){
  if (gpsView == GV_REC){ trkTap(x, y); return; }
  if (gpsView == GV_PLACE){ if (!plBusy && !plAskAt){ plForce = true; plState = gps.location.isValid() ? "aggiorno..." : "serve il fix GPS"; } return; }
  if (gpsView == GV_TRIP || gpsView == GV_HOME || gpsView == GV_STAT){
    if (gpsArmAt && millis() - gpsArmAt < 2000){
      gpsArmAt = 0;
      if (gpsView == GV_STAT){ gpsReset(2); gpsSyncState = "GPS riavviato"; M5.Speaker.tone(1800, 80); }
      else if (gpsView == GV_TRIP){ tripReset(); gpsSyncState = "viaggio azzerato"; }
      else if (!gps.location.isValid()) gpsSyncState = "serve il fix GPS";
      else { wptSet(true, gps.location.lat(), gps.location.lng()); gpsSyncState = "punto salvato!"; M5.Speaker.tone(2600, 60); }
    } else { gpsArmAt = millis(); gpsSyncState = gpsView == GV_STAT ? "tocca ancora: riavvia" : "tocca ancora: conferma"; }
  } else if (gpsView == GV_SKY){
    static uint32_t lastTap = 0;   // doppio tocco = due tocchi entro 400 ms
    if (lastTap && millis() - lastTap < 400){ gpsSkyLegend = !gpsSkyLegend; lastTap = 0; } else lastTap = millis();
  } else gpsTimeSync();
}
// ================= PAGINA METEO: ORA / PROSSIME ORE / PROSSIMI GIORNI =================
const char* WX_VIEW[] = { "ORA", "PROSSIME ORE", "PROSSIMI GIORNI" };
// icona: di notte il sereno e' una luna
void drawWxIconDN(int cx, int cy, int r, int code, bool day, uint32_t t){
  int cat = wmoCat(code);
  if (cat == WX_CLEAR && !day){
    canvas.fillCircle(cx, cy, (int)(r * 0.55f), 0xEF5D);
    canvas.fillCircle(cx + (int)(r * 0.25f), cy - (int)(r * 0.18f), (int)(r * 0.48f), COL_BG);
    return;
  }
  drawWxIcon(cx, cy, r, cat, t);
}
uint16_t tempCol(float t){ return t < 0 ? 0x7DFF : t < 10 ? 0x5DDF : t < 20 ? TFT_GREEN : t < 28 ? TFT_YELLOW : TFT_ORANGE; }
String hhmm(time_t t){ struct tm* x = localtime(&t); char b[6]; snprintf(b, sizeof(b), "%02d:%02d", x ? x->tm_hour : 0, x ? x->tm_min : 0); return String(b); }

void renderWxNow(int y0){
  drawWxIconDN(W/2, y0 + 26, 24, wxCode >= 0 ? wxCode : catToWmo(wxCat), wxIsDay, millis());
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(&fonts::Font7); canvas.setTextSize(0.85f); canvas.setTextColor(tempCol(wxTemp), COL_BG);
  int ti = (int)roundf(wxTemp);
  canvas.drawString(String(ti).c_str(), W/2 - 6, y0 + 70);
  int tw = canvas.textWidth(String(ti).c_str());
  canvas.setTextSize(1); canvas.setTextFont(&fonts::Font2);
  canvas.drawString("C", W/2 - 6 + tw / 2 + 9, y0 + 58);
  canvas.drawCircle(W/2 - 6 + tw / 2 + 3, y0 + 52, 2, tempCol(wxTemp));   // il simbolo dei gradi
  canvas.setTextColor(TFT_WHITE, COL_BG); canvas.drawString(wxDesc.c_str(), W/2, y0 + 98);
  canvas.setTextFont(&fonts::Font0);
  int y = y0 + 108; char b[24];
  snprintf(b, sizeof(b), "%.0f C", wxFeels);                         wifiRow(y, "percepita", b, tempCol(wxFeels)); y += 11;
  snprintf(b, sizeof(b), "%.0f %%", wxHum);                          wifiRow(y, "umidita'", b, TFT_WHITE); y += 11;
  snprintf(b, sizeof(b), "%.0f km/h %s", wxWindSpd, windDir(wxWindDir)); wifiRow(y, "vento", b, wxWindSpd > 40 ? TFT_ORANGE : TFT_WHITE); y += 11;
  snprintf(b, sizeof(b), "%.0f hPa", wxPress);                       wifiRow(y, "pressione", b, TFT_WHITE); y += 11;
  if (wxSunrise){ wifiRow(y, "alba / tramonto", hhmm(wxSunrise) + " " + hhmm(wxSunset), TFT_YELLOW); }
}

void renderWxHours(int y0){
  if (wxHCount < 2){ canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("nessuna previsione oraria", W/2, H/2); return; }
  // icone ogni 3 ore
  for (int i = 0; i < wxHCount; i += 3){
    int x = 10 + i * (W - 20) / (wxHCount - 1);
    drawWxIconDN(x, y0 + 10, 8, wxHCode[i], true, millis() + i * 300);
  }
  // linea della temperatura
  float mn = 1e9, mx = -1e9; for (int i = 0; i < wxHCount; i++){ mn = min(mn, wxHTemp[i]); mx = max(mx, wxHTemp[i]); }
  if (mx - mn < 4){ float c = (mx + mn) / 2; mn = c - 2; mx = c + 2; }
  const int gx = 10, gw = W - 20, gy = y0 + 32, gh = 64;
  int px = 0, py = 0;
  for (int i = 0; i < wxHCount; i++){
    int x = gx + i * gw / (wxHCount - 1);
    int y = gy + gh - (int)((wxHTemp[i] - mn) / (mx - mn) * gh);
    if (i) canvas.drawWideLine(px, py, x, y, 2, tempCol(wxHTemp[i]));
    canvas.fillCircle(x, y, 2, tempCol(wxHTemp[i]));
    if (i % 3 == 0){
      canvas.setTextDatum(bottom_center); canvas.setTextColor(TFT_WHITE, COL_BG);
      canvas.drawString(String((int)roundf(wxHTemp[i])).c_str(), x, y - 4);
    }
    px = x; py = y;
  }
  // barre della probabilita' di pioggia
  const int ry = gy + gh + 14, rh = 40;
  canvas.drawFastHLine(gx - 4, ry + rh, gw + 8, COL_LINE);
  int bw = max(3, gw / wxHCount - 2);
  for (int i = 0; i < wxHCount; i++){
    int x = gx + i * gw / (wxHCount - 1) - bw / 2;
    int h = wxHRain[i] * rh / 100;
    if (h) canvas.fillRect(x, ry + rh - h, bw, h, wxHRain[i] >= 60 ? 0x2B7F : 0x5DDF);
  }
  canvas.setTextDatum(top_left); canvas.setTextColor(0x5DDF, COL_BG); canvas.drawString("pioggia %", gx - 4, ry - 10);
  // ore
  canvas.setTextDatum(top_center); canvas.setTextColor(COL_MUTED, COL_BG);
  for (int i = 0; i < wxHCount; i += 3){
    time_t t = wxHTime[i]; struct tm* x = localtime(&t);
    char b[4]; snprintf(b, sizeof(b), "%02d", x ? x->tm_hour : 0);
    canvas.drawString(b, gx + i * gw / (wxHCount - 1), ry + rh + 3);
  }
}

void renderWxDays(int y0){
  if (!wxDCount){ canvas.setTextDatum(middle_center); canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("nessuna previsione", W/2, H/2); return; }
  static const char* DN[] = { "Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab" };
  float mn = 1e9, mx = -1e9; for (int i = 0; i < wxDCount; i++){ mn = min(mn, wxDMin[i]); mx = max(mx, wxDMax[i]); }
  if (mx - mn < 1) mx = mn + 1;
  const int rowH = 33;
  for (int i = 0; i < wxDCount; i++){
    int y = y0 + 2 + i * rowH;
    canvas.fillRoundRect(2, y, W - 4, rowH - 3, 4, COL_PANEL);
    time_t t = wxDTime[i]; struct tm* x = localtime(&t);
    canvas.setTextDatum(middle_left); canvas.setTextColor(i == 0 ? COL_ACCENT : TFT_WHITE, COL_PANEL);
    canvas.drawString(i == 0 ? "Oggi" : DN[x ? x->tm_wday : 0], 6, y + 9);
    drawWxIconDN(17, y + 22, 7, wxDCode[i], true, millis() + i * 400);
    if (wxDRain[i] >= 20){ canvas.setTextColor(0x5DDF, COL_PANEL); canvas.drawString((String(wxDRain[i]) + "%").c_str(), 30, y + 22); }
    // barra min-max sulla scala dei 5 giorni
    int bx = 58, bw = W - 64;
    int x0 = bx + (int)((wxDMin[i] - mn) / (mx - mn) * bw), x1 = bx + (int)((wxDMax[i] - mn) / (mx - mn) * bw);
    canvas.fillRoundRect(x0, y + 20, max(4, x1 - x0), 5, 2, tempCol(wxDMax[i]));
    canvas.setTextDatum(middle_left);  canvas.setTextColor(0x5DDF, COL_PANEL);         canvas.drawString(String((int)roundf(wxDMin[i])).c_str(), bx, y + 9);
    canvas.setTextDatum(middle_right); canvas.setTextColor(tempCol(wxDMax[i]), COL_PANEL); canvas.drawString(String((int)roundf(wxDMax[i])).c_str(), W - 6, y + 9);
  }
}

void renderWeather(){
  canvas.fillSprite(COL_BG); statusBar();
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  char t[32]; snprintf(t, sizeof(t), "%s  %d/3", WX_VIEW[wxView], wxView + 1);
  canvas.setTextColor(COL_ACCENT, COL_BG); canvas.drawString(t, W/2, BAR_H + 8);
  int y0 = BAR_H + 18;
  if (!wxHaveData){
    double la, lo; bool loc = wxLocation(la, lo);
    canvas.setTextColor(TFT_WHITE, COL_BG); canvas.drawString("nessun dato meteo", W/2, H/2 - 40);
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString(loc ? "posizione: ok" : "posizione: manca", W/2, H/2 - 16);
    canvas.drawString(gWifiSsid.length() ? "WiFi: impostato" : "WiFi: manca", W/2, H/2 - 4);
    canvas.drawString("oppure dall'app:", W/2, H/2 + 18);
    canvas.drawString("Meteo > Manda al Nesso", W/2, H/2 + 30);
  } else {
    switch (wxView){ case 0: renderWxNow(y0); break; case 1: renderWxHours(y0); break; default: renderWxDays(y0); }
  }
  canvas.setTextFont(&fonts::Font0); canvas.setTextDatum(middle_center);
  if (wxBusy || !wxHaveData) { canvas.setTextColor(wxBusy ? TFT_YELLOW : COL_MUTED, COL_BG); canvas.drawString(wxState.c_str(), W/2, H - 22); }
  else {
    canvas.setTextColor(COL_MUTED, COL_BG);
    uint32_t age = (millis() - wxUpdated) / 60000;
    String s = (age < 1 ? String("ora") : (age < 120 ? String(age) + " min fa" : hhmm(wxUpdatedAt))) + " - " + wxSource;
    canvas.drawString(s.c_str(), W/2, H - 22);
  }
  canvas.setTextColor(COL_MUTED, COL_BG); canvas.drawString("tocco: aggiorna", W/2, H - 10);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}

// sulla pagina METEO, con dati vecchi (> 30 min) e WiFi impostato: aggiorno da solo
void weatherAutoPoll(){
  if (page != PG_WEATHER || wxBusy || !screenOn || millis() - pageEnterAt < 2500) return;
  bool stale = !wxHaveData || millis() - wxUpdated > 30 * 60000UL;
  if (!stale || (wxTriedAt && millis() - wxTriedAt < 10 * 60000UL)) return;
  double la, lo; if (!wxLocation(la, lo) || gWifiSsid.length() == 0) return;
  wxTriedAt = millis();
  weatherFetch(); render();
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
  pageEnterAt = millis();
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
  if(page==PG_MOUSE){ mouseInit(); mouseCalibrate(); mouseHold=false; mBtns=0; }
  if(page==PG_GPS)     { gpsInit(); gpsSyncState=""; gpsArmAt=0; }   // la vista resta quella di prima
  if(page==PG_WEATHER) { gpsInit(); }   // serve il GPS anche qui per la posizione
  autoRotate(true);   // COMPANION in orizzontale, il resto in verticale; si gira col dispositivo
  M5.Display.setBrightness(255);   // backlight sempre acceso (no PWM su questo HW)
  render();
}
void key2Action(){
  switch(page){
    case PG_DRAW:  canvas.fillRect(0,BAR_H,W,H-BAR_H-PAL_H,TFT_BLACK); break;
    case PG_LEVEL: levelKey2(); break;
    case PG_WIFI:  wifiKey2(); break;
    case PG_LORA:  loraKey2(); break;
    case PG_IR:    irKey2(); break;
    case PG_TORCH: torchKey2(); break;
    case PG_CRONO: cronoKey2(); break;
    case PG_GAME:  gameKey2(); break;
    case PG_MOUSE: mouseClick(); break;
    case PG_GPS:     gpsView=(gpsView+1)%GPS_VIEWS; gpsArmAt=0; gpsSyncState=""; break;
    case PG_WEATHER: wxView=(wxView+1)%3; break;
    case PG_SETUP:
      setupMode=(setupMode+1)%NUM_SETUP; stArm=0;
      break;
    default: break;
  }
  render();
}
void handleTap(int x,int y){
  if(page==PG_GAME){ gameTap(x,y); return; }
  if(page==PG_TORCH){ torchTap(x,y); render(); return; }
  if(page==PG_DRAW){
    if(y>=H-PAL_H){ int sw=W/NPEN; int i=x/sw; if(i>=0&&i<NPEN) penIdx=i; render(); }
    return;
  }
  if(page==PG_WIFI){ wifiTap(x,y); render(); return; }
  if(page==PG_LEVEL){ levelTap(x,y); render(); return; }
  if(page==PG_LORA){ loraTap(x,y); render(); return; }
  if(page==PG_IR){ irTap(x,y); render(); return; }
  if(page==PG_CRONO){ cronoTap(x,y); render(); return; }
  if(page==PG_MOUSE){ mouseTap(x,y); render(); return; }
  if(page==PG_GPS){ gpsTap(x,y); render(); return; }
  if(page==PG_WEATHER){ wxTriedAt=millis(); weatherFetch(); render(); return; }   // tocco = aggiorna ora
  if(page==PG_SETUP){ setupTap(x,y); render(); return; }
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
uint32_t actlSubs = 0;   // bit per connessione: chi e' iscritto agli EVENTI (cioe' l'app)
bool appListening(){ return actlSubs != 0 && bleConnected; }   // se sbaglio, dopo 6 s si passa al WiFi
class AppEvtCB : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic* c, NimBLEConnInfo& info, uint16_t sub) override {
    uint32_t bit = 1UL << (info.getConnHandle() & 31);
    if (sub) actlSubs |= bit; else actlSubs &= ~bit;
  }
};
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
  static AppEvtCB ecb; actlEvt->setCallbacks(&ecb);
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
  else if (c == "wxset" && n >= 8){   // meteo dal telefono (Open-Meteo): niente WiFi sul Nesso
    wxTemp = f[1].toFloat(); wxFeels = f[2].toFloat(); wxHum = f[3].toFloat();
    wxPress = f[4].toFloat(); wxWindSpd = f[5].toFloat();
    wxCat = constrain((int)f[6].toInt(), 0, (int)WX_OTHER); wxDesc = f[7];
    // campi in piu' (app 1.2): codice WMO, giorno/notte, direzione del vento, alba, tramonto
    wxCode = n >= 9 ? f[8].toInt() : catToWmo(wxCat);
    wxIsDay = n >= 10 ? f[9] != "0" : true;
    wxWindDir = n >= 11 ? f[10].toFloat() : -1;
    if (n >= 13){ wxSunrise = f[11].toInt(); wxSunset = f[12].toInt(); }
    wxHaveData = true; wxUpdated = millis(); wxUpdatedAt = time(nullptr); wxSource = "telefono"; wxState = "dal telefono";
    appEvt("ok\twxset");
    if (page == PG_WEATHER) render();
  }
  else if (c == "wxh" && n >= 3){     // ore: wxh inizio n (epoch temp pioggia% codice) x n
    int st = constrain((int)f[1].toInt(), 0, WX_HN - 1), k = f[2].toInt();
    for (int i = 0; i < k && st + i < WX_HN && 3 + i * 4 + 3 < n + 0 + 1; i++){
      int b = 3 + i * 4; if (b + 3 >= n) break;
      wxHTime[st + i] = f[b].toInt(); wxHTemp[st + i] = f[b + 1].toFloat(); wxHRain[st + i] = f[b + 2].toInt(); wxHCode[st + i] = f[b + 3].toInt();
      wxHCount = max(wxHCount * (st > 0), st + i + 1);
    }
    if (page == PG_WEATHER) render();
  }
  else if (c == "wxd" && n >= 3){     // giorni: wxd inizio n (epoch codice max min pioggia%) x n
    int st = constrain((int)f[1].toInt(), 0, WX_DN - 1), k = f[2].toInt();
    for (int i = 0; i < k && st + i < WX_DN; i++){
      int b = 3 + i * 5; if (b + 4 >= n) break;
      wxDTime[st + i] = f[b].toInt(); wxDCode[st + i] = f[b + 1].toInt(); wxDMax[st + i] = f[b + 2].toFloat(); wxDMin[st + i] = f[b + 3].toFloat(); wxDRain[st + i] = f[b + 4].toInt();
      wxDCount = max(wxDCount * (st > 0), st + i + 1);
    }
    if (page == PG_WEATHER) render();
  }
  else if (c == "wxfc" && n >= 2){    // vecchio formato (app 1.0/1.1): ogni 3 ore, categoria
    int k = constrain((int)f[1].toInt(), 0, WX_HN); wxHCount = 0;
    for (int i = 0; i < k && 2 + i * 3 + 2 < n; i++){
      wxHTime[i] = f[2 + i * 3].toInt(); wxHTemp[i] = f[3 + i * 3].toFloat(); wxHRain[i] = 0;
      wxHCode[i] = catToWmo(f[4 + i * 3].toInt()); wxHCount = i + 1;
    }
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
  else if (c == "gpsfeed"){   // "gpsfeed\t1" attiva (scade dopo 30 s senza rinnovo), "gpsfeed\t0" spegne
    gpsInit();
    bool on = n >= 2 && f[1] == "1";
    gpsFeedUntil = on ? millis() + 30000 : 0;
    if (!on) appEvt("gpsf\toff");
  }
  else if (c == "wpt" && n >= 3){
    double la = f[1].toDouble(), lo = f[2].toDouble();
    if (la >= -90 && la <= 90 && lo >= -180 && lo <= 180 && (la != 0 || lo != 0)){ wptSet(true, la, lo); appEvt("ok\twpt"); }
    else appEvt("err\twpt\tposizione non valida");
  }
  else if (c == "place"){             // risposta dell'app a "place?": nome, provincia, regione, lat, lon
    if (n >= 6 && f[1].length()) placeSet(f[1], f[2], f[3], f[4].toDouble(), f[5].toDouble(), "telefono");
    else if (plAskAt){ plAskAt = millis() - 6000; }   // il telefono non lo sa: passo subito al WiFi
  }
  else if (c == "gpsrst"){ gpsReset(n >= 2 ? f[1].toInt() : 2); appEvt("ok\tgpsrst"); }
  else if (c == "wpthere"){
    if (gps.location.isValid()){ wptSet(true, gps.location.lat(), gps.location.lng()); appEvt("ok\twpt"); }
    else appEvt("err\twpt\til Nesso non ha il fix GPS");
  }
  else if (c == "wptclear"){ wptSet(false, 0, 0); appEvt("ok\twptclear"); }
  else if (c == "trip0"){ tripReset(); appEvt("ok\ttrip0"); }
  else if (c == "trkget" && n >= 2) appTrkSend(f[1].toInt());
  else if (c == "trkclear") appEvt(trkOn ? "err\ttrkclear\tprima ferma la registrazione" : trkClear() ? "ok\ttrkclear" : "err\ttrkclear\terrore di memoria");
  else if (c == "gpstime"){
    bool ok = gpsTimeSync();
    appEvt(String("gpstime\t") + (ok ? "ok" : "fail") + "\t" + gpsSyncState);
  }
  else if (appLoraCmd(c, f, n)) { /* LoRa */ }
  else appEvt("err\t" + c + "\tcomando sconosciuto");
  appStatusPush();
}

// GPS del telefono: riga corta ogni secondo, l'app la passa ad Android come posizione fittizia
// gpsf fix lat lon alt kmh rotta hdop usati eta_ms   (senza fix: gpsf 0 usati, ogni 5 s)
void appFeedPush(bool fix){
  char b[120];
  if (!fix) snprintf(b, sizeof(b), "gpsf\t0\t%d", satUsedCount());
  else snprintf(b, sizeof(b), "gpsf\t1\t%.7f\t%.7f\t%.1f\t%.2f\t%.1f\t%.2f\t%d\t%lu",
    gps.location.lat(), gps.location.lng(),
    gps.altitude.isValid() ? gps.altitude.meters() : -9999.0,
    gps.speed.isValid() ? gps.speed.kmph() : -1.0,
    gps.course.isValid() ? gps.course.deg() : -1.0,
    gps.hdop.isValid() ? gps.hdop.hdop() : 99.0,
    satUsedCount(), (unsigned long)gps.location.age());
  appEvt(String(b));
}

// traccia per l'app: 64 punti da "from" in poi, 8 per riga: trk indice hex (t lat lon alt, little endian, 14 byte l'uno).
// L'app chiede il gruppo dopo quando ha ricevuto questo, e richiede da dove manca se si perde una notifica.
void appTrkSend(uint32_t from){
  for (int r = 0; r < 8 && from < trkN; r++){
    TrkPt p[8]; int k = min((uint32_t)8, trkN - from);
    if (esp_partition_read(trkPart, TRK_OFF + (from + 1) * sizeof(TrkPt), p, k * sizeof(TrkPt)) != ESP_OK){ appEvt("err\ttrkget\tlettura della traccia non riuscita"); return; }
    char b[240]; int l = snprintf(b, sizeof(b), "trk\t%lu\t", (unsigned long)from);
    for (int i = 0; i < k; i++) for (int j = 0; j < 14; j++) l += snprintf(b + l, sizeof(b) - l, "%02x", ((uint8_t*)&p[i])[j]);
    appEvt(String(b));
    from += k;
  }
}

// posizione per l'app (scheda GPS), una riga TAB:
// gps conn fix lat lon alt kmh rotta usati visti hdop tripKm tripMax secMoto wptOk wLat wLon etaFix
void appGpsPush(){
  bool loc = gps.location.isValid();
  satPrune();
  char b[240];
  snprintf(b, sizeof(b), "gps\t%d\t%d\t%.6f\t%.6f\t%.0f\t%.1f\t%.0f\t%d\t%d\t%.1f\t%.3f\t%.0f\t%lu\t%d\t%.6f\t%.6f\t%ld",
    gpsModuleConnected() ? 1 : 0, gpsFixType(),
    loc ? gps.location.lat() : 0.0, loc ? gps.location.lng() : 0.0,
    gps.altitude.isValid() ? gps.altitude.meters() : 0.0,
    gps.speed.isValid() ? gps.speed.kmph() : 0.0,
    gps.course.isValid() ? gps.course.deg() : -1.0,
    satUsedCount(), gSatN, gps.hdop.isValid() ? gps.hdop.hdop() : 99.0,
    tripKm, tripMaxKmh, (unsigned long)(tripMoveMs / 1000),
    wptOk ? 1 : 0, wptLat, wptLon, loc ? (long)(gps.location.age() / 1000) : -1L);
  // in coda (le app vecchie leggono solo i campi sopra): antenna snrMax sat>=30 conSegnale ttff_s da_s aiuto
  int snrMax, n30, nSig; satSnrStats(snrMax, n30, nSig);
  size_t l = strlen(b);
  snprintf(b + l, sizeof(b) - l, "\t%s\t%d\t%d\t%d\t%lu\t%lu\t%.3s", gpsAnt, snrMax, n30, nSig,
    (unsigned long)((gpsTtff + 999) / 1000), (unsigned long)((millis() - gpsT0) / 1000), strncmp(casicLast, "nessuna", 7) ? casicLast : "-");
  appEvt(String(b));
  // gmod: versione del modulo e DOP (riga a parte: la "gps" e' gia' vicina ai 247 byte di una notifica)
  char m[120];
  float pd = gpsPdop(), vd = gpsVdop();
  snprintf(m, sizeof(m), "gmod\t%s\t%s\t%.1f\t%.1f\t%s", gpsSw[0] ? gpsSw : "-", gpsIc[0] ? gpsIc : "-", pd, vd, gpsQualName(gpsQual()));   // campo 5: tipo di fix (app 1.3.3)
  appEvt(String(m));
  // trkinfo registra punti inizio fine (epoch): traccia GPX salvata
  snprintf(m, sizeof(m), "trkinfo\t%d\t%lu\t%lu\t%lu", trkOn ? 1 : 0, (unsigned long)trkN, (unsigned long)trkT0, (unsigned long)trkT1);
  appEvt(String(m));
  // gsat sys,prn,elev,snr,usato,azimut;... ordinati per SNR, a blocchi di 12 per stare in una notifica BLE (MTU 247):
  // il primo blocco e' "gsat" (le app 1.3.1 leggono solo questo e i primi 5 campi), i successivi "gsat+"
  int idx[MAX_SATS]; for (int i = 0; i < gSatN; i++) idx[i] = i;
  std::sort(idx, idx + gSatN, [](int a, int c){ return gSats[a].snr > gSats[c].snr; });
  for (int k0 = 0; k0 == 0 || k0 < gSatN; k0 += 12){
    String g = k0 == 0 ? "gsat\t" : "gsat+\t";
    for (int k = k0; k < gSatN && k < k0 + 12; k++){
      const GSat& t = gSats[idx[k]];
      g += String(t.sys) + "," + t.prn + "," + t.el + "," + t.snr + "," + (satUsed(t.sys, t.prn) ? 1 : 0) + "," + t.az + ";";
    }
    appEvt(g);
  }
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
  static uint32_t lastFeed = 0;
  if (bleConnected && gpsFeedUntil && (int32_t)(gpsFeedUntil - millis()) > 0 && millis() - lastFeed >= 950){
    bool fix = gps.location.isValid() && gps.location.age() < 1500;
    if (fix || millis() - lastFeed > 5000){ lastFeed = millis(); appFeedPush(fix); }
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
  trkLoad();                               // traccia GPX salvata
  irLoadBrand(); irNumInit();              // telecomando: marca della TV salvata
  torchLoad();                             // torcia: modo, colore ed effetto salvati
  gameLoad();                              // record dei giochi
  mouseLoadPrefs();                        // mouse: sensibilita' e vista
  setupLoadPrefs();                        // volume e pagina all'accensione
  levelLoad();
  gpsInit();   // GPS acceso da subito: riceve l'aiuto e cerca i satelliti anche fuori dalla pagina GPS
  page = startPage;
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
  { static uint32_t prev = 0; uint32_t now = millis(); if (prev && now - prev > loopMaxMs){ loopMaxMs = now - prev; loopMaxAt = now; } prev = now; loopCount++; }
  M5.update();
  companionPollSerial();   // dati dal PC (Desktop Companion): letti sempre, su qualsiasi pagina
  appCtlPoll();            // comandi dall'app Android via BLE (anche a schermo spento)
  cronoPoll();             // timer e pomodoro contano su tutte le pagine (e suonano)
  // batteria: leggo il fuel gauge solo ogni 2 s. L'I2C continuo ad ogni loop
  // disturbava la lettura dei pulsanti (anch'essi su I2C) -> falsi KEY1.
  static uint32_t lastBatt=0;
  if(gLevel<0 || millis()-lastBatt>2000){
    lastBatt=millis(); gLevel=M5.Power.getBatteryLevel(); gChg=((int)M5.Power.isCharging())>0;
    { auto cs=M5.Power.getChargeState(); gUsb = cs==m5::charge_state_t::charging || cs==m5::charge_state_t::full; }
    batteryLog();                         // storico per il grafico della pagina SETUP
  }

  // --- input + risparmio schermo ---
  // KEY1/KEY2 con debounce a 60 ms per ignorare i falsi tocchi da glitch I2C
  static Btn k1, k2;
  bool btnA = keyPressed(k1, M5.BtnA.isPressed(), 60);
  bool btnB = keyPressed(k2, M5.BtnB.isPressed(), 60);
  bool down = M5.Touch.getCount()>0; auto t=M5.Touch.getDetail();
  int tx=t.x, ty=t.y;
  if(btnA || btnB || down) lastActivity=millis();
  // sveglia del timer/pomodoro: il primo tasto o tocco la ferma e basta
  if(alarmOn && (btnA || btnB || (down && !touchPrev))){ alarmStop(); touchPrev = down; render(); return; }

  if(!screenOn){                          // schermo spento: il primo input riaccende e basta
    if(btnA || btnB || down || (page==PG_GPS && gUsb)) wakeScreen();   // GPS: attacco l'USB -> si riaccende da solo
    if(page==PG_LORA || loraBg()) handleLoraRx();   // pagina LoRa, app che guarda o ricerca preset
    loraScanPoll();
    handleGpsRx();                        // GPS: una volta acceso, legge sempre (il viaggio continua a contare)
    return;
  }
  uint32_t scrTo = SCR_TIMEOUTS[scrIdx];
  bool compLive = page==PG_COMP && (companionPcConnected() || companionPhoneLive());   // il companion resta acceso col PC collegato
  bool gpsUsb = page==PG_GPS && gUsb;   // GPS sotto USB (es. in auto): schermo sempre acceso
  if(scrTo>0 && page!=PG_TORCH && page!=PG_GAME && !compLive && !gpsUsb && !alarmOn && millis()-lastActivity>scrTo){ sleepScreen(); return; }

  if(millis()-lastBlink>800){ lastBlink=millis(); ledOn=!ledOn; setLed(ledOn); }

  if(btnA){ page=(page+1)%PG_COUNT; onEnter(); }   // KEY1 scorre le pagine
  if(page==PG_COMP) companionKey(k2.state);        // COMPANION: KEY2 breve/lungo come il tasto del robot
  else if(page==PG_MOUSE) mouseKey(k2.state);      // MOUSE: KEY2 e' il tasto sinistro (premi/rilascia)
  else if(btnB){ key2Action(); }                   // KEY2 azione della pagina

  if(down && !touchPrev) handleTap(tx,ty);
  if(page==PG_IR) irHold(down, tx, ty);   // VOL/CH tenuti premuti si ripetono
  if(page==PG_TORCH) torchTouch(down, tx, ty);   // slider del colore trascinabili
  if(page==PG_GAME) gameTouch(down, tx, ty);      // serpente: trascinamento
  if(page==PG_MOUSE) mouseTouch(down, tx, ty);    // touchpad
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
  gpsAidRetry();
  gpsLastSave();   // ultima posizione buona in flash, per l'avvio rapido
  handleGpsRx();   // NMEA: una volta acceso il GPS (pagina GPS o METEO) lo leggo sempre, cosi' il viaggio continua a contare

  wifiPoll();                               // scansioni WiFi asincrone (lista e misura)
  weatherAutoPoll();
  placePoll();                              // GPS > COMUNE: chiede il nome al telefono o via WiFi                        // METEO: dati vecchi -> aggiorno da solo via WiFi

  if(page==PG_IR && irMsg && millis()-irMsg>1500){ irMsg=0; irState="pronto"; }

  // air-mouse: aggiorno il movimento ad ogni giro di loop (non solo al refresh
  // schermo) cosi' il puntatore resta fluido anche col display a 120 ms.
  if(page==PG_MOUSE && mouseView==MV_AIR) mouseUpdate();   // il polso muove il cursore solo nella vista AIR MOUSE

  // refresh: il gioco e il mouse girano piu' veloci (~25 fps), le altre pagine ogni 120 ms
  autoRotate(false);   // se il Nesso viene capovolto, gira lo schermo
  static uint32_t lr=0, lg=0;
  if(page==PG_COMP || page==PG_GAME || page==PG_MOUSE || page==PG_TORCH || page==PG_LEVEL || (page==PG_CRONO && (alarmOn || (cronoRun && cronoView==CV_SW))) || (page==PG_WEATHER && wxHaveData && wxView==0)){ if(millis()-lg>40){ lg=millis(); render(); } }
  else if(millis()-lr>120){ lr=millis(); render(); }
}