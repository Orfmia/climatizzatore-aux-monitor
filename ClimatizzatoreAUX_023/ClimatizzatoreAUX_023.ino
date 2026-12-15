/*
 * =====================================================================================
 *  AUX AC Standalone Monitor - ESP32
 * =====================================================================================
 *  Sketch indipendente (NON usa ESPHome) che:
 *   1) Crea una rete WiFi in modalita' Access Point
 *   2) Espone un web server HTTP con una pagina che mostra in tempo reale i sensori
 *      del climatizzatore AUX (temperature, stato display, sbrinamento, potenza
 *      inverter, modalita', ventola, alette, ecc.)
 *   3) Dialoga via UART con la scheda del climatizzatore reimplementando il protocollo
 *      binario usato dal componente ESPHome di GrKoR:
 *      https://github.com/GrKoR/esphome_aux_ac_component
 *
 *  Il protocollo (pacchetti, CRC16, layout dei byte di stato) e' stato ricostruito
 *  leggendo il sorgente components/aux_ac/aux_ac.h di quel progetto. Non esiste una
 *  libreria ufficiale del protocollo: questa e' una reimplementazione "from scratch"
 *  in puro Arduino/ESP32, pensata per la sola LETTURA dei sensori (non invia comandi
 *  di accensione/spegnimento/modalita' al climatizzatore).
 *
 * =====================================================================================
 *  COLLEGAMENTO HARDWARE
 * =====================================================================================
 *  Il climatizzatore AUX comunica a 4800 baud, 8 bit dati, parita' PARI (EVEN),
 *  1 stop bit, TTL 3.3V/5V a seconda del modello (verificare col modulo WiFi
 *  originale del climatizzatore, che di solito e' un ESP8266/ESP32 con lo stesso
 *  connettore). Fare riferimento a:
 *  https://github.com/GrKoR/esphome_aux_ac_component/blob/master/docs/HARDWARE-EN.md
 *
 *  Collegamenti (usando UART2 hardware dell'ESP32):
 *      TX del climatizzatore  -> RX2 (GPIO16, modificabile sotto)
 *      RX del climatizzatore  -> TX2 (GPIO17, modificabile sotto)
 *      GND climatizzatore     -> GND ESP32
 *
 *  ATTENZIONE: se il climatizzatore lavora a 5V logici e la tua ESP32 non tollera 5V
 *  sull'ingresso RX, serve un livellatore di livello (level shifter) o un partitore
 *  resistivo. Verifica sempre la tensione prima di collegare.
 *
 *  ATTENZIONE PIN: NON usare GPIO1/GPIO3! Sono i pin TX0/RX0 collegati al chip
 *  USB-seriale della scheda e usati dal Monitor Seriale dell'IDE Arduino. Se li
 *  usi anche per l'UART verso il climatizzatore, i due segnali entrano in
 *  conflitto sullo stesso filo fisico e sia il log di debug sia la comunicazione
 *  con il climatizzatore diventano inaffidabili.
 *
 * =====================================================================================
 *  LIBRERIE RICHIESTE (incluse nel core ESP32 di Arduino, nessuna libreria esterna)
 * =====================================================================================
 *  - WiFi.h
 *  - WebServer.h
 *  - HardwareSerial (Serial2)
 *
 * =====================================================================================
 * ESP32-EnergyLogger - Logger Energetico ESP32 - PZEM004T
 * Copyright (C) 2026 Giuseppe Mian
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://gnu.org>.
 * -------------------------------------------------------------------------------------
 * Questo programma è software libero: puoi ridistribuirlo e/o modificarlo
 * secondo i termini della GNU General Public License pubblicata dalla
 * Free Software Foundation, nella versione 3 della licenza o (a tua scelta)
 * qualsiasi versione successiva.
 *
 * Questo programma è distribuito nella speranza che sia utile,
 * ma SENZA ALCUNA GARANZIA; senza neppure la garanzia implicita di
 * COMMERCIABILITÀ o IDONEITÀ PER UN PARTICOLARE SCOPO. Vedi la
 * GNU General Public License per maggiori dettagli.
 *
 * Dovresti aver ricevuto una copia della GNU General Public License
 * insieme a questo programma. In caso contrario, vedi <https://gnu.org>.
 *
 * Nota: questa è una traduzione non ufficiale a scopo informativo;
 * per i termini legalmente vincolanti fare riferimento al testo originale in inglese.
 */

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <stdarg.h>
#include <math.h>   // isnan(), lroundf() - importate quasi sempre implicitamente in
                    // ambiente Arduino, ma l'include esplicito blinda la compilazione
                    // se un futuro aggiornamento del core cambiasse gli header inclusi

// ============================================================================
// ============================  CONFIGURAZIONE  =============================
// ============================================================================

// --- Access Point WiFi ---
const char *AP_SSID     = "AUX-AC-Monitor";
const char *AP_PASSWORD = "";   // almeno 8 caratteri, oppure "" per rete aperta

// --- Debug via Monitor Seriale USB ---
// 0 = solo eventi principali (avvio, connessione/disconnessione, errori)
// 1 = normale (aggiunge ricezione stati small/big con valori riassunti)
// 2 = verboso (aggiunge dump esadecimale di ogni pacchetto RX/TX)
#define DEBUG_LEVEL 1
#define DEBUG_BAUD  115200

// --- UART verso il climatizzatore ---
// ATTENZIONE: NON usare GPIO1/3 (USB/Monitor seriale) ne' GPIO16/17 se la tua
// scheda e' una variante WROVER con PSRAM. Su un DOIT ESP32 DEVKIT V1 (modulo
// WROOM-32, senza PSRAM) i pin 16/17 sono liberi e sono la scelta standard per
// Serial2. Altri pin generalmente sicuri: 4, 5, 18, 19, 21, 22, 23, 25, 32, 33.
// Da evitare sempre: 0, 2, 12, 15 (strapping), 6-11 (flash SPI), 1, 3 (USB).
#define AC_UART_NUM      2          // usa Serial2 (UART hardware)
#define AC_RX_PIN        16         // GPIO collegato al TX del climatizzatore
#define AC_TX_PIN        17         // GPIO collegato al RX del climatizzatore
#define AC_BAUD          4800

// --- Timing protocollo ---
#define AC_PACKET_TIMEOUT_MS     300   // timeout ricezione pacchetto (byte-to-byte)
#define AC_STATUS_REQUEST_MS     3500  // ogni quanto chiedere un nuovo stato (alternando small/big)
#define AC_CONNECTION_TIMEOUT_MS 15000 // se non arrivano ping da tanto, consideriamo il clima "offline"
#define AC_MIN_TX_INTERVAL_MS    80    // pausa minima tra due trasmissioni consecutive, per dare
                                        // tempo alla scheda del climatizzatore (4800 baud) di elaborare

HardwareSerial ACSerial(AC_UART_NUM);
WebServer server(80);

// Captive portal: reindirizza automaticamente qualsiasi dominio richiesto
// dallo smartphone verso la dashboard (come le reti Wi-Fi di hotel/aeroporti),
// cosi' non serve digitare a mano l'IP 192.168.4.1 nel browser.
DNSServer dnsServer;
#define DNS_PORT 53

// ============================================================================
// ========================  COSTANTI DEL PROTOCOLLO  ========================
// ============================================================================
// Fonte: https://github.com/GrKoR/esphome_aux_ac_component/blob/master/components/aux_ac/aux_ac.h

#define AC_HEADER_SIZE      8
#define AC_BUFFER_SIZE      48     // margine di sicurezza (pacchetti reali max ~35 byte)

#define AC_PACKET_START_BYTE 0xBB
#define AC_PACKET_ANSWER     0x80  // flag "risposta del modulo wifi" da mettere nell'header in uscita

// Tipi di pacchetto (header byte 2)
#define AC_PTYPE_PING  0x01
#define AC_PTYPE_CMD   0x06
#define AC_PTYPE_INFO  0x07
#define AC_PTYPE_INIT  0x09
#define AC_PTYPE_UNKN  0x0B

// Tipi di comando/stato (primo byte utile del body per i pacchetti INFO/CMD)
#define AC_CMD_SET_PARAMS     0x01
#define AC_CMD_STATUS_SMALL   0x11
#define AC_CMD_STATUS_BIG     0x21

// Maschere per il pacchetto di stato "small" (offset relativi all'inizio del body)
#define AC_LOUVERH_MASK        0xE0
#define AC_FANSPEED_MASK       0xE0
#define AC_FANTURBO_MASK       0x40
#define AC_FANMUTE_MASK        0x80
#define AC_MODE_MASK           0xE0
#define AC_TEMPERATURE_UNIT_MASK 0x02
#define AC_SLEEP_MASK          0x04
#define AC_POWER_MASK          0x20
#define AC_HEALTH_MASK         0x02
#define AC_HEALTH_STATUS_MASK  0x01
#define AC_CLEAN_MASK          0x04
#define AC_DISPLAY_MASK        0x10
#define AC_MILDEW_MASK         0x08

// ============================================================================
// ==============================  STRUTTURE  =================================
// ============================================================================

// Buffer generico per un pacchetto grezzo (header + body + crc)
struct RawPacket {
  uint8_t data[AC_BUFFER_SIZE];
  uint8_t len;   // byte totali validi in data[]
};

// Stato "aggregato" del climatizzatore, aggiornato dal parser e letto dal web server
struct ACStatus {
  bool     hasConnection      = false;
  uint32_t lastPingMillis     = 0;
  uint32_t lastSmallUpdateMs  = 0;
  uint32_t lastBigUpdateMs    = 0;

  // --- dal pacchetto "small status" ---
  float    targetTemperature  = NAN;
  uint8_t  vLouver             = 0xFF;   // codice 0..7
  uint8_t  hLouver              = 0xFF;   // 0x00 swing, 0x20 off(aux), 0xE0 off(alt)
  uint8_t  fanSpeedRaw          = 0xFF;   // AC_FANSPEED_*
  bool     fanTurbo             = false;
  bool     fanMute              = false;
  uint8_t  modeRaw               = 0xFF;   // AC_MODE_*
  bool     fahrenheit            = false;
  bool     sleepMode             = false;
  bool     power                 = false;
  bool     health                = false;
  bool     healthFault           = false;
  bool     clean                 = false;
  bool     displayOn             = false;
  bool     mildewOn              = false;  // antifungus
  bool     powerLimitEnabled     = false;
  uint8_t  powerLimitValue       = 0;

  // --- dal pacchetto "big status" ---
  bool     isInverter            = false;
  float    ambientTemperature    = NAN;   // T1 - temperatura ambiente (aria interna)
  float    outdoorTemperature    = NAN;   // T4 - temperatura aria esterna
  float    inboundTemperature    = NAN;   // T2 - temperatura scambiatore/evaporatore interno
  float    outboundTemperature   = NAN;   // T3 - temperatura scambiatore/condensatore esterno
  float    compressorTemperature = NAN;   // Tp - temperatura gas di scarico compressore
  uint8_t  realFanSpeed           = 0xFF;
  uint8_t  inverterPower          = 0;    // 0..100 %
  bool     defrost                = false;

  // --- byte NON decodificati del pacchetto "big status" ---
  // Nel sorgente originale del protocollo questi byte sono commentati come
  // "не расшифрован" (non decodificato) dallo stesso autore che ha
  // reverse-engineerato il resto del protocollo: potrebbero contenere
  // frequenza compressore, step della valvola EEV, corrente/tensione o
  // stato valvola 4 vie richiesti, ma NON esiste una mappatura affidabile.
  // Li esponiamo come valori grezzi per permettere un'eventuale indagine
  // sul campo (es. correlazione con una pinza amperometrica), non come dati
  // interpretati.
  uint8_t  rawUnknown1 = 0;   // "zero3"  - posizione body[8]
  uint8_t  rawUnknown2 = 0;   // "zero4"  - posizione body[10]
  uint8_t  rawUnknown3 = 0;   // "zero9"  - posizione body[15]
  uint8_t  rawUnknown4 = 0;   // "zero11" - posizione body[17]
  uint8_t  rawUnknown5 = 0;   // "zero12" - posizione body[18]
  uint8_t  rawUnknown6 = 0;   // "zero13" - posizione body[19]
  uint8_t  rawUnknown7 = 0;   // "zero14" - posizione body[20]
};

ACStatus acStatus;

// ============================================================================
// ==========================  STORICO DATI (RAM)  ============================
// ============================================================================
// Un campione ogni 60s in un buffer circolare in RAM. Scelta preferita alla
// scrittura su flash (LittleFS/SPIFFS) per due motivi:
//  1) Zero rischio di corruzione del file system in caso di spegnimento
//     brusco (staccare l'alimentazione a meta' scrittura) - scenario comune
//     con uno strumento diagnostico portatile usato sul campo.
//  2) Lo storico e' pensato per la sessione di diagnosi in corso, non come
//     log permanente multi-giorno: la RAM e' piu' che sufficiente e molto
//     piu' semplice/robusta.
//
// Costo RAM: HISTORY_MAX_SAMPLES * sizeof(HistorySample) byte statici.
// Nota sul padding: la struct ha 19 byte di campi (4+2+2+2+2+2+2+1+1+1), ma il
// compilatore la allinea a multipli di 4 byte a causa di "tSec" (uint32_t),
// aggiungendo 1 byte finale di padding -> sizeof() reale = 20 byte.
// Con i valori di default: 1440 campioni * 20 byte = ~28 KB (su ~300 KB
// disponibili sull'ESP32: comunque trascurabile). Per estendere lo storico
// (es. 48h) basta aumentare HISTORY_MAX_SAMPLES.
//
// Si potrebbe forzare la dimensione esatta a 19 byte con
// __attribute__((packed)), ma qui non lo faccio: risparmierebbe pochi KB
// totali (differenza irrilevante su questo budget RAM) al costo di accessi
// non allineati alla memoria (leggermente piu' lenti, e potenzialmente
// rilevanti se in futuro questa struct venisse salvata/letta a blocchi da
// un file su flash, dove il layout esatto conterebbe davvero). Finche' lo
// storico resta in RAM, l'allineamento naturale e' la scelta piu' semplice
// e robusta.

#define HISTORY_INTERVAL_MS   60000   // un campione al minuto
#define HISTORY_MAX_SAMPLES   1440    // 24 ore di storico a 1 campione/minuto

struct HistorySample {
  uint32_t tSec;              // secondi trascorsi dall'avvio della registrazione
  int16_t  ambientTempX10;    // T1 - temperatura *10 (0.1 C di risoluzione); INT16_MIN = non disponibile
  int16_t  outdoorTempX10;    // T4
  int16_t  targetTempX10;
  int16_t  compressorTempX10; // Tp
  int16_t  inboundTempX10;    // T2 - batteria interna
  int16_t  outboundTempX10;   // T3 - batteria esterna
  uint8_t  inverterPower;     // 0..100 %
  uint8_t  modeRaw;           // stesso formato di acStatus.modeRaw (decodificabile con modeToString())
  uint8_t  flags;             // bit0=power, bit1=defrost, bit2=hasConnection
};

HistorySample history[HISTORY_MAX_SAMPLES];
uint16_t historyHead   = 0;   // prossimo indice libero da scrivere (buffer circolare)
uint16_t historyCount  = 0;   // quanti campioni validi sono presenti (fino a HISTORY_MAX_SAMPLES)
uint32_t lastHistorySampleMs = 0;
uint32_t historyStartMs      = 0;   // istante millis() di riferimento per tSec

// ============================================================================
// ============================  UTILITY CRC16  ===============================
// ============================================================================
// Algoritmo identico a quello del componente ESPHome (somma a blocchi da 16 bit,
// riporto sui 16 bit alti sommato ai bassi, poi complemento a uno).

uint16_t calcCRC16(const uint8_t *data, uint8_t len) {
  uint8_t buf[AC_BUFFER_SIZE];
  memset(buf, 0, sizeof(buf));
  if (len > AC_BUFFER_SIZE) len = AC_BUFFER_SIZE;
  memcpy(buf, data, len);

  uint8_t L = len;
  if (L % 2 == 1) L++;   // se dispari, il buffer (gia' azzerato) fa da padding

  uint32_t crc = 0;
  for (uint8_t i = 0; i < L; i += 2) {
    uint32_t word = ((uint32_t)buf[i] << 8) + buf[i + 1];
    crc += word;
  }
  crc = (crc >> 16) + (crc & 0xFFFF);
  crc = ~crc;
  return (uint16_t)(crc & 0xFFFF);
}

// Scrive il CRC calcolato sui primi `payloadLen` byte di pkt, subito dopo di essi.
// NB: sul filo il CRC viene scritto "byte alto, byte basso" (vedi _setCRC16 originale).
void appendCRC(uint8_t *pkt, uint8_t payloadLen) {
  uint16_t crc = calcCRC16(pkt, payloadLen);
  pkt[payloadLen]     = (uint8_t)((crc >> 8) & 0xFF);
  pkt[payloadLen + 1] = (uint8_t)(crc & 0xFF);
}

// Verifica il CRC di un pacchetto ricevuto (header + body), CRC nei 2 byte finali.
bool checkCRC(const uint8_t *pkt, uint8_t headerPlusBodyLen) {
  uint16_t crc = calcCRC16(pkt, headerPlusBodyLen);
  uint8_t expHi = (uint8_t)((crc >> 8) & 0xFF);
  uint8_t expLo = (uint8_t)(crc & 0xFF);
  return (pkt[headerPlusBodyLen] == expHi) && (pkt[headerPlusBodyLen + 1] == expLo);
}

// ============================================================================
// =========================  COSTRUZIONE PACCHETTI  ==========================
// ============================================================================

void buildHeader(uint8_t *pkt, uint8_t packetType, uint8_t wifiFlag, uint8_t pingAnswer01, uint8_t bodyLen) {
  memset(pkt, 0, AC_HEADER_SIZE);
  pkt[0] = AC_PACKET_START_BYTE;
  pkt[1] = 0x00;           // unknown1
  pkt[2] = packetType;
  pkt[3] = wifiFlag;
  pkt[4] = pingAnswer01;
  pkt[5] = 0x00;           // unknown2
  pkt[6] = bodyLen;
  pkt[7] = 0x00;           // unknown3
}

// Risposta al ping periodico del climatizzatore (obbligatoria per restare "agganciati")
uint8_t buildPingAnswer(uint8_t *pkt) {
  buildHeader(pkt, AC_PTYPE_PING, AC_PACKET_ANSWER, 0x01, 8);
  pkt[8]  = 0x1C;
  pkt[9]  = 0x27;
  pkt[10] = 0x00; pkt[11] = 0x00; pkt[12] = 0x00;
  pkt[13] = 0x00; pkt[14] = 0x00; pkt[15] = 0x00;
  appendCRC(pkt, AC_HEADER_SIZE + 8);
  return AC_HEADER_SIZE + 8 + 2;  // lunghezza totale pacchetto
}

// Richiesta pacchetto di stato "small" (parametri impostati dall'utente)
uint8_t buildRequestStatusSmall(uint8_t *pkt) {
  buildHeader(pkt, AC_PTYPE_CMD, AC_PACKET_ANSWER, 0x00, 2);
  pkt[8] = AC_CMD_STATUS_SMALL;
  pkt[9] = 0x01;
  appendCRC(pkt, AC_HEADER_SIZE + 2);
  return AC_HEADER_SIZE + 2 + 2;
}

// Richiesta pacchetto di stato "big" (temperature, potenza inverter, sbrinamento...)
uint8_t buildRequestStatusBig(uint8_t *pkt) {
  buildHeader(pkt, AC_PTYPE_CMD, AC_PACKET_ANSWER, 0x00, 2);
  pkt[8] = AC_CMD_STATUS_BIG;
  pkt[9] = 0x01;
  appendCRC(pkt, AC_HEADER_SIZE + 2);
  return AC_HEADER_SIZE + 2 + 2;
}

// ============================================================================
// ==========================  PARSING DEI PACCHETTI  =========================
// ============================================================================

void parseSmallStatus(const uint8_t *body, uint8_t bodyLen) {
  if (bodyLen < 15) return;

  uint8_t b2  = body[2];
  uint8_t vL  = b2 & 0x07;
  uint8_t tInt = (b2 >> 3) & 0x1F;

  uint8_t hL  = body[3] & AC_LOUVERH_MASK;

  uint8_t fanSpeed = body[5] & AC_FANSPEED_MASK;
  uint8_t fanTM    = body[6];
  bool turbo = fanTM & AC_FANTURBO_MASK;
  bool mute  = fanTM & AC_FANMUTE_MASK;

  uint8_t modeB = body[7];
  uint8_t mode  = modeB & AC_MODE_MASK;
  bool fahrenheit = modeB & AC_TEMPERATURE_UNIT_MASK;
  bool sleep = modeB & AC_SLEEP_MASK;

  uint8_t status = body[10];
  bool power  = status & AC_POWER_MASK;
  bool health = status & AC_HEALTH_MASK;
  bool healthFault = status & AC_HEALTH_STATUS_MASK;
  bool clean  = status & AC_CLEAN_MASK;

  uint8_t dispMildew = body[12];
  bool display = dispMildew & AC_DISPLAY_MASK;
  bool mildew  = dispMildew & AC_MILDEW_MASK;

  uint8_t powLim = body[13];
  bool powLimEnable = powLim & 0x80;
  uint8_t powLimValue = powLim & 0x7F;

  uint8_t tFracDec = body[14];

  acStatus.targetTemperature = 8.0f + (float)tInt + ((float)tFracDec / 10.0f);
  acStatus.vLouver = vL;
  acStatus.hLouver = hL;
  acStatus.fanSpeedRaw = fanSpeed;
  acStatus.fanTurbo = turbo;
  acStatus.fanMute = mute;
  acStatus.modeRaw = mode;
  acStatus.fahrenheit = fahrenheit;
  acStatus.sleepMode = sleep;
  acStatus.power = power;
  acStatus.health = health;
  acStatus.healthFault = healthFault;
  acStatus.clean = clean;
  acStatus.displayOn = display;
  acStatus.mildewOn = mildew;
  acStatus.powerLimitEnabled = powLimEnable;
  acStatus.powerLimitValue = powLimValue;

  acStatus.lastSmallUpdateMs = millis();

#if DEBUG_LEVEL >= 1
  Serial.printf("[STATUS-SMALL] power=%s mode=0x%02X target=%.1f fan=0x%02X turbo=%d mute=%d display=%s sleep=%d clean=%d\n",
                power ? "ON" : "OFF", mode, acStatus.targetTemperature, fanSpeed, turbo, mute,
                display ? "ON" : "OFF", sleep, clean);
#endif
}

void parseBigStatus(const uint8_t *body, uint8_t bodyLen) {
  if (bodyLen < 24) return;   // se il modello invia pacchetti piu' corti, i controlli sotto proteggono comunque

  bool isInverter = (body[2] >> 5) & 0x01;

  bool defrostMode = (body[4] >> 5) & 0x01;

  uint8_t realFan = body[5] & 0x07;

  uint8_t ambientInt = body[7];
  uint8_t inTempInt  = body[9];
  uint8_t outdoorT   = body[12];
  uint8_t outTempInt = body[13];
  uint8_t compT      = body[14];
  uint8_t invPower   = body[16];
  uint8_t ambientFrac = body[23] & 0x0F;

  acStatus.isInverter = isInverter;
  acStatus.ambientTemperature = (float)ambientInt - 0x20 + ((float)ambientFrac / 10.0f);
  acStatus.inboundTemperature = (float)inTempInt - 0x20;
  acStatus.outdoorTemperature = (float)outdoorT - 0x20;
  acStatus.outboundTemperature = (float)outTempInt - 0x20;
  acStatus.compressorTemperature = (float)compT - 0x20;
  acStatus.realFanSpeed = realFan;
  acStatus.inverterPower = invPower;
  acStatus.defrost = defrostMode;

  // Byte non decodificati: li catturiamo grezzi, senza interpretazione,
  // per eventuale indagine sul campo (vedi commento nella struct ACStatus).
  acStatus.rawUnknown1 = body[8];
  acStatus.rawUnknown2 = body[10];
  acStatus.rawUnknown3 = body[15];
  acStatus.rawUnknown4 = body[17];
  acStatus.rawUnknown5 = body[18];
  acStatus.rawUnknown6 = body[19];
  acStatus.rawUnknown7 = body[20];

  acStatus.lastBigUpdateMs = millis();

#if DEBUG_LEVEL >= 1
  Serial.printf("[STATUS-BIG] ambient=%.1f outdoor=%.1f inbound=%.1f outbound=%.1f compressor=%.1f inverterPower=%u%% defrost=%s inverter=%s raw=[%02X %02X %02X %02X %02X %02X %02X]\n",
                acStatus.ambientTemperature, acStatus.outdoorTemperature, acStatus.inboundTemperature,
                acStatus.outboundTemperature, acStatus.compressorTemperature, invPower,
                defrostMode ? "ON" : "OFF", isInverter ? "SI" : "NO",
                acStatus.rawUnknown1, acStatus.rawUnknown2, acStatus.rawUnknown3,
                acStatus.rawUnknown4, acStatus.rawUnknown5, acStatus.rawUnknown6, acStatus.rawUnknown7);
#endif
}

// ============================================================================
// ========================  MACCHINA A STATI RICEZIONE  ======================
// ============================================================================

enum RxState { RX_WAIT_START, RX_HEADER, RX_BODY, RX_CRC };

RxState  rxState = RX_WAIT_START;
uint8_t  rxBuf[AC_BUFFER_SIZE];
uint8_t  rxIndex = 0;
uint8_t  rxBodyLen = 0;
uint32_t rxLastByteMs = 0;

// --- scheduler di invio (un solo comando alla volta, con priorita' alla risposta al ping) ---
enum TxTask { TX_NONE, TX_PING_ANSWER, TX_REQ_SMALL, TX_REQ_BIG };
TxTask   pendingTx = TX_NONE;
uint32_t lastStatusRequestMs = 0;
bool     nextRequestIsSmall = true;
uint32_t lastTxTimeMs = 0;   // istante dell'ultima trasmissione, per la pausa minima tra invii

// Log grezzo circolare per debug (ultimi pacchetti ricevuti, in esadecimale).
// Uso buffer "char" a dimensione fissa invece di String: su ESP32 l'uso
// intensivo di String (specialmente se chiamato spesso, es. per rumore sulla
// UART non collegata) puo' frammentare/corrompere l'heap e causare crash
// "Guru Meditation" intermittenti. I buffer fissi evitano allocazioni dinamiche.
#define RAW_LOG_LINES  15
#define RAW_LOG_LINELEN 96   // "TAG: " + fino a ~28 byte in hex ("FF " x 28 = 84) + margine
char    rawLog[RAW_LOG_LINES][RAW_LOG_LINELEN];
uint8_t rawLogIndex = 0;
bool    rawLogFilled = false;

void pushRawLog(const uint8_t *pkt, uint8_t len, const char *tag) {
  char *dst = rawLog[rawLogIndex];
  int n = snprintf(dst, RAW_LOG_LINELEN, "%s: ", tag);
  for (uint8_t i = 0; i < len && n < RAW_LOG_LINELEN - 4; i++) {
    n += snprintf(dst + n, RAW_LOG_LINELEN - n, "%02X ", pkt[i]);
  }
  rawLogIndex = (rawLogIndex + 1) % RAW_LOG_LINES;
  if (rawLogIndex == 0) rawLogFilled = true;

#if DEBUG_LEVEL >= 2
  Serial.println(dst);
#endif
}

void sendPacket(const uint8_t *pkt, uint8_t len, const char *tag) {
  ACSerial.write(pkt, len);
  ACSerial.flush();
  pushRawLog(pkt, len, tag);
  lastTxTimeMs = millis();   // memorizza l'istante dell'ultimo invio (pausa minima tra TX)
}

void resetRx() {
  rxState = RX_WAIT_START;
  rxIndex = 0;
  rxBodyLen = 0;
}

void handlePacket() {
  // rxBuf contiene: header(8) + body(rxBodyLen) + crc(2)
  uint8_t packetType = rxBuf[2];

  if (!checkCRC(rxBuf, AC_HEADER_SIZE + rxBodyLen)) {
    pushRawLog(rxBuf, AC_HEADER_SIZE + rxBodyLen + 2, "CRC-ERR");
#if DEBUG_LEVEL >= 1
    Serial.println("[UART] Pacchetto scartato: CRC non valido");
#endif
    return;
  }

  pushRawLog(rxBuf, AC_HEADER_SIZE + rxBodyLen + 2, "RX");

  switch (packetType) {
    case AC_PTYPE_PING:
      // Il climatizzatore manda un ping ogni ~3s: bisogna rispondere per restare agganciati
      if (!acStatus.hasConnection) {
#if DEBUG_LEVEL >= 0
        Serial.println("[UART] Ping ricevuto: climatizzatore AGGANCIATO.");
#endif
      }
      acStatus.hasConnection = true;
      acStatus.lastPingMillis = millis();
      pendingTx = TX_PING_ANSWER;
      break;

    case AC_PTYPE_INFO: {
      if (rxBodyLen < 2) break;
      uint8_t infoType = rxBuf[AC_HEADER_SIZE + 1];
      const uint8_t *body = &rxBuf[AC_HEADER_SIZE];
      if (infoType == AC_CMD_STATUS_SMALL) {
        parseSmallStatus(body, rxBodyLen);
      } else if (infoType == AC_CMD_STATUS_BIG || (infoType >= 0x20 && infoType <= 0x2F)) {
        parseBigStatus(body, rxBodyLen);
      }
      // AC_CMD_SET_PARAMS (0x01): risposta a un comando di set, non gestito
      // in questo sketch di sola lettura.
      break;
    }

    default:
      // AC_PTYPE_CMD / AC_PTYPE_INIT / AC_PTYPE_UNKN: non gestiti, solo log
#if DEBUG_LEVEL >= 2
      Serial.printf("[UART] Pacchetto tipo 0x%02X non gestito (solo log)\n", packetType);
#endif
      break;
  }
}

void pollUart() {
  while (ACSerial.available()) {
    uint8_t b = ACSerial.read();
    rxLastByteMs = millis();

    switch (rxState) {
      case RX_WAIT_START:
        if (b == AC_PACKET_START_BYTE) {
          rxBuf[0] = b;
          rxIndex = 1;
          rxState = RX_HEADER;
        }
        break;

      case RX_HEADER:
        rxBuf[rxIndex++] = b;
        if (rxIndex == AC_HEADER_SIZE) {
          rxBodyLen = rxBuf[6];
          if (AC_HEADER_SIZE + rxBodyLen + 2 > AC_BUFFER_SIZE) {
            // pacchetto anomalo/troppo lungo per il buffer: scarta
#if DEBUG_LEVEL >= 2
            Serial.printf("[UART] Header scartato: body_length=%u troppo grande\n", rxBodyLen);
#endif
            resetRx();
            break;
          }
          rxState = (rxBodyLen == 0) ? RX_CRC : RX_BODY;
        }
        break;

      case RX_BODY:
        rxBuf[rxIndex++] = b;
        if (rxIndex == AC_HEADER_SIZE + rxBodyLen) {
          rxState = RX_CRC;
        }
        break;

      case RX_CRC:
        rxBuf[rxIndex++] = b;
        if (rxIndex == AC_HEADER_SIZE + rxBodyLen + 2) {
          handlePacket();
          resetRx();
        }
        break;
    }
  }

  // timeout: se siamo a meta' di un pacchetto da troppo tempo, si riparte da capo
  if (rxState != RX_WAIT_START && (millis() - rxLastByteMs) > AC_PACKET_TIMEOUT_MS) {
#if DEBUG_LEVEL >= 2
    Serial.println("[UART] Timeout ricezione pacchetto: reset macchina a stati");
#endif
    resetRx();
  }

  // connessione persa se non arrivano piu' ping da tanto tempo
  if (acStatus.hasConnection && (millis() - acStatus.lastPingMillis) > AC_CONNECTION_TIMEOUT_MS) {
    acStatus.hasConnection = false;
#if DEBUG_LEVEL >= 0
    Serial.println("[UART] Connessione PERSA: nessun ping da oltre 15 secondi.");
#endif
  }
}

// ============================================================================
// =========================  REGISTRAZIONE STORICO  ==========================
// ============================================================================

// Converte un float in un intero *10 (0.1 unita' di risoluzione), con
// INT16_MIN come valore sentinella per "dato non disponibile" (NAN).
int16_t floatToX10(float v) {
  if (isnan(v)) return INT16_MIN;
  return (int16_t)lroundf(v * 10.0f);
}

// Operazione inversa: scrive il valore *10 come stringa decimale "X.Y" in
// buf, oppure stringa vuota se il valore e' la sentinella "non disponibile"
// (cosi' nel CSV il campo risulta semplicemente vuoto).
void x10ToStr(int16_t v, char *buf, size_t bufSize) {
  if (v == INT16_MIN) { buf[0] = '\0'; return; }
  int whole = v / 10;
  int frac = abs(v % 10);
  if (v < 0 && whole == 0) {
    // caso speciale: valori tra -0.9 e -0.1, altrimenti il segno andrebbe perso
    // (es. -5/10 tronca a 0 in C, "perdendo" il segno del numero originale)
    snprintf(buf, bufSize, "-0.%d", frac);
  } else {
    snprintf(buf, bufSize, "%d.%d", whole, frac);
  }
}

// Salva un campione nel buffer circolare in RAM con i valori correnti di acStatus.
void recordHistorySample() {
  HistorySample &s = history[historyHead];
  s.tSec = (millis() - historyStartMs) / 1000;
  s.ambientTempX10    = floatToX10(acStatus.ambientTemperature);
  s.outdoorTempX10    = floatToX10(acStatus.outdoorTemperature);
  s.targetTempX10     = floatToX10(acStatus.targetTemperature);
  s.compressorTempX10 = floatToX10(acStatus.compressorTemperature);
  s.inboundTempX10    = floatToX10(acStatus.inboundTemperature);
  s.outboundTempX10   = floatToX10(acStatus.outboundTemperature);
  s.inverterPower     = acStatus.inverterPower;
  s.modeRaw           = acStatus.modeRaw;
  s.flags = 0;
  if (acStatus.power)         s.flags |= 0x01;
  if (acStatus.defrost)       s.flags |= 0x02;
  if (acStatus.hasConnection) s.flags |= 0x04;

  historyHead = (historyHead + 1) % HISTORY_MAX_SAMPLES;
  if (historyCount < HISTORY_MAX_SAMPLES) historyCount++;

#if DEBUG_LEVEL >= 1
  Serial.printf("[HISTORY] Campione salvato: t=%lus totale=%u/%u\n",
                (unsigned long)s.tSec, historyCount, HISTORY_MAX_SAMPLES);
#endif
}

// Da chiamare nel loop(): scatta ogni HISTORY_INTERVAL_MS senza bloccare.
void driveHistoryLogging() {
  if (millis() - lastHistorySampleMs >= HISTORY_INTERVAL_MS) {
    lastHistorySampleMs = millis();
    recordHistorySample();
  }
}

void driveTx() {
  // Non inviare nulla mentre siamo a meta' della ricezione di un pacchetto
  if (rxState != RX_WAIT_START) return;

  // Pausa minima tra due trasmissioni consecutive: a 4800 baud la scheda del
  // climatizzatore ha bisogno di un po' di tempo per elaborare ogni pacchetto
  // prima di riceverne un altro (es. subito dopo la risposta al ping).
  if (millis() - lastTxTimeMs < AC_MIN_TX_INTERVAL_MS) return;

  if (pendingTx == TX_PING_ANSWER) {
    uint8_t pkt[AC_BUFFER_SIZE];
    uint8_t len = buildPingAnswer(pkt);
    sendPacket(pkt, len, "TX-PING-ANS");
    pendingTx = TX_NONE;

    // subito dopo aver risposto al ping e' un buon momento per chiedere lo stato,
    // se e' passato abbastanza tempo dall'ultima richiesta
    if (acStatus.hasConnection && (millis() - lastStatusRequestMs) > AC_STATUS_REQUEST_MS) {
      pendingTx = nextRequestIsSmall ? TX_REQ_SMALL : TX_REQ_BIG;
    }
    return;
  }

  if (pendingTx == TX_REQ_SMALL) {
    uint8_t pkt[AC_BUFFER_SIZE];
    uint8_t len = buildRequestStatusSmall(pkt);
    sendPacket(pkt, len, "TX-REQ-SMALL");
    pendingTx = TX_NONE;
    lastStatusRequestMs = millis();
    nextRequestIsSmall = false;
#if DEBUG_LEVEL >= 2
    Serial.println("[UART] Richiesta stato SMALL inviata");
#endif
    return;
  }

  if (pendingTx == TX_REQ_BIG) {
    uint8_t pkt[AC_BUFFER_SIZE];
    uint8_t len = buildRequestStatusBig(pkt);
    sendPacket(pkt, len, "TX-REQ-BIG");
    pendingTx = TX_NONE;
    lastStatusRequestMs = millis();
    nextRequestIsSmall = true;
#if DEBUG_LEVEL >= 2
    Serial.println("[UART] Richiesta stato BIG inviata");
#endif
    return;
  }
}

// ============================================================================
// ===============================  HELPERS TESTO  ============================
// ============================================================================

const char *modeToString(uint8_t modeRaw) {
  switch (modeRaw) {
    case 0x00: return "Auto";
    case 0x20: return "Cool";
    case 0x40: return "Dry";
    case 0x80: return "Heat";
    case 0xC0: return "Fan";
    default:   return "Sconosciuto";
  }
}

const char *fanSpeedToString(uint8_t fanRaw) {
  switch (fanRaw) {
    case 0x20: return "Alta";
    case 0x40: return "Media";
    case 0x60: return "Bassa";
    case 0xA0: return "Auto";
    default:   return "Sconosciuta";
  }
}

const char *realFanToString(uint8_t v) {
  switch (v) {
    case 0x00: return "Ferma";
    case 0x01: return "Silenziosa";
    case 0x02: return "Bassa";
    case 0x04: return "Media";
    case 0x06: return "Alta";
    case 0x07: return "Turbo";
    default:   return "Sconosciuta";
  }
}

const char *vLouverToString(uint8_t v) {
  switch (v) {
    case 0x00: return "Oscillazione";
    case 0x01: return "Alto";
    case 0x02: return "Medio-alto";
    case 0x03: return "Medio";
    case 0x04: return "Medio-basso";
    case 0x05: return "Basso";
    case 0x07: return "Ferme (posizione libera)";
    default:   return "Sconosciuta";
  }
}

const char *hLouverToString(uint8_t v) {
  switch (v) {
    case 0x00: return "Oscillazione";
    case 0x20: return "Ferme";
    case 0xE0: return "Ferme";
    default:   return "Sconosciuta";
  }
}

// ----------------------------------------------------------------------------
// Helper per scrivere in sicurezza dentro un buffer a dimensione fissa con
// snprintf, accumulando un indice "n" che puo' crescere oltre bufSize (e'
// il comportamento normale di snprintf: ritorna quanto AVREBBE scritto se
// il buffer fosse stato abbastanza grande). Centralizzare qui la protezione
// evita di dover ripetere un operatore ternario ad ogni singola chiamata
// (facile da dimenticare in una riga futura) e protegge anche l'aritmetica
// del puntatore, non solo la dimensione passata a snprintf: se n supera
// bufSize, "buf + n" uscirebbe dai limiti dell'array (undefined behavior
// anche passando dimensione 0), quindi il puntatore viene "agganciato" al
// massimo a buf+bufSize (che e' l'unica posizione valida oltre l'ultimo
// elemento secondo lo standard C).
// ----------------------------------------------------------------------------

static inline char *safeBufPtr(char *buf, size_t bufSize, int n) {
  if (n < 0) n = 0;
  return ((size_t)n < bufSize) ? (buf + n) : (buf + bufSize);
}

static inline size_t safeBufRemain(size_t bufSize, int n) {
  return ((size_t)n < bufSize) ? (bufSize - (size_t)n) : 0;
}

// Scrive un valore float nel buffer, oppure "null" se il dato non e' ancora
// disponibile (NAN). Ritorna il nuovo indice di scrittura (stile snprintf).
int appendFloatOrNull(char *buf, size_t bufSize, int n, float v) {
  char *dst = safeBufPtr(buf, bufSize, n);
  size_t remain = safeBufRemain(bufSize, n);
  int written = isnan(v) ? snprintf(dst, remain, "null") : snprintf(dst, remain, "%.1f", v);
  if (written < 0) written = 0;  // snprintf puo' restituire -1 in caso di errore di codifica
  return n + written;
}

// Come snprintf, ma con controllo automatico dei limiti del buffer (dimensione
// E puntatore). Da usare per ogni pezzo di JSON/testo composto in piu' passaggi.
int appendf(char *buf, size_t bufSize, int n, const char *fmt, ...) {
  char *dst = safeBufPtr(buf, bufSize, n);
  size_t remain = safeBufRemain(bufSize, n);
  va_list args;
  va_start(args, fmt);
  int written = vsnprintf(dst, remain, fmt, args);
  va_end(args);
  if (written < 0) written = 0;
  return n + written;
}

// ============================================================================
// ================================  WEB SERVER  ==============================
// ============================================================================

#include "webpage.h"

void handleRoot() {
#if DEBUG_LEVEL >= 1
  Serial.printf("[WEB] GET /  da %s\n", server.client().remoteIP().toString().c_str());
#endif
  server.send_P(200, "text/html", INDEX_HTML);
}

// Buffer fisso per il JSON di stato: evita allocazioni dinamiche ripetute
// (String) che su ESP32, se usate molto spesso, possono frammentare l'heap
// e causare crash intermittenti (Guru Meditation).
#define JSON_BUF_SIZE 1100
char jsonBuf[JSON_BUF_SIZE];

void handleApiStatus() {
  int n = 0;
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "{");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"hasConnection\":%s,", acStatus.hasConnection ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"power\":%s,", acStatus.power ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"mode\":\"%s\",", modeToString(acStatus.modeRaw));
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"fanSpeed\":\"%s\",", fanSpeedToString(acStatus.fanSpeedRaw));
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"realFanSpeed\":\"%s\",", realFanToString(acStatus.realFanSpeed));
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"fanTurbo\":%s,", acStatus.fanTurbo ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"fanMute\":%s,", acStatus.fanMute ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"vLouver\":\"%s\",", vLouverToString(acStatus.vLouver));
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"hLouver\":\"%s\",", hLouverToString(acStatus.hLouver));
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"sleepMode\":%s,", acStatus.sleepMode ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"health\":%s,", acStatus.health ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"clean\":%s,", acStatus.clean ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"displayOn\":%s,", acStatus.displayOn ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"mildewOn\":%s,", acStatus.mildewOn ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"powerLimitEnabled\":%s,", acStatus.powerLimitEnabled ? "true" : "false");
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"powerLimitValue\":%u,", acStatus.powerLimitValue);
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, "\"targetTemperature\":");
  n = appendFloatOrNull(jsonBuf, JSON_BUF_SIZE, n, acStatus.targetTemperature);
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, ",\"ambientTemperature\":");
  n = appendFloatOrNull(jsonBuf, JSON_BUF_SIZE, n, acStatus.ambientTemperature);
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, ",\"outdoorTemperature\":");
  n = appendFloatOrNull(jsonBuf, JSON_BUF_SIZE, n, acStatus.outdoorTemperature);
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, ",\"inboundTemperature\":");
  n = appendFloatOrNull(jsonBuf, JSON_BUF_SIZE, n, acStatus.inboundTemperature);
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, ",\"outboundTemperature\":");
  n = appendFloatOrNull(jsonBuf, JSON_BUF_SIZE, n, acStatus.outboundTemperature);
  n = appendf(jsonBuf, JSON_BUF_SIZE, n, ",\"compressorTemperature\":");
  n = appendFloatOrNull(jsonBuf, JSON_BUF_SIZE, n, acStatus.compressorTemperature);
  n = appendf(jsonBuf, JSON_BUF_SIZE, n,
              ",\"inverterPower\":%u,\"isInverter\":%s,\"defrost\":%s,"
              "\"rawUnknownBytes\":[\"0x%02X\",\"0x%02X\",\"0x%02X\",\"0x%02X\",\"0x%02X\",\"0x%02X\",\"0x%02X\"],"
              "\"lastSmallUpdateAgoMs\":%lu,\"lastBigUpdateAgoMs\":%lu}",
              acStatus.inverterPower,
              acStatus.isInverter ? "true" : "false",
              acStatus.defrost ? "true" : "false",
              acStatus.rawUnknown1, acStatus.rawUnknown2, acStatus.rawUnknown3,
              acStatus.rawUnknown4, acStatus.rawUnknown5, acStatus.rawUnknown6, acStatus.rawUnknown7,
              (unsigned long)(millis() - acStatus.lastSmallUpdateMs),
              (unsigned long)(millis() - acStatus.lastBigUpdateMs));

#if DEBUG_LEVEL >= 2
  Serial.printf("[WEB] GET /api/status da %s\n", server.client().remoteIP().toString().c_str());
#endif
  // Alcuni browser mobili (in particolare Safari/iOS in contesto captive
  // portal) tendono a mettere in cache risposte GET ripetute sullo stesso URL
  // per risparmiare banda, mostrando dati "congelati" nonostante il firmware
  // stia gia' inviando valori aggiornati. Questo header lo impedisce.
  server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  server.send(200, "application/json", jsonBuf);
}

// Buffer fisso per il log grezzo (stessa motivazione: niente String dinamiche)
#define LOG_OUT_SIZE (RAW_LOG_LINES * RAW_LOG_LINELEN + 64)
char logOutBuf[LOG_OUT_SIZE];

void handleApiLog() {
  int n = 0;
  bool any = false;
  uint8_t start = rawLogFilled ? rawLogIndex : 0;
  uint8_t count = rawLogFilled ? RAW_LOG_LINES : rawLogIndex;

  for (uint8_t i = 0; i < count; i++) {
    uint8_t idx = (start + i) % RAW_LOG_LINES;
    if (rawLog[idx][0] != '\0') {
      any = true;
      n = appendf(logOutBuf, LOG_OUT_SIZE, n, "%s\n", rawLog[idx]);
    }
  }
  if (!any) {
    snprintf(logOutBuf, LOG_OUT_SIZE, "Nessun pacchetto ricevuto ancora...");
  }
  server.send(200, "text/plain", logOutBuf);
}

// Serve lo storico completo come CSV, in streaming a piccoli blocchi (non in
// un unico buffer) perche' con 1440 campioni il contenuto puo' superare
// abbondantemente qualunque buffer fisso ragionevole. L'header
// Content-Disposition fa si' che il browser lo tratti come download quando
// l'utente clicca il link; se invece viene richiesto via fetch() (come fa il
// grafico nella pagina), l'header viene semplicemente ignorato e si ottiene
// il testo del CSV.
void handleDataCsv() {
#if DEBUG_LEVEL >= 1
  Serial.printf("[WEB] GET /data.csv da %s (%u campioni in storico)\n",
                server.client().remoteIP().toString().c_str(), historyCount);
#endif

  server.sendHeader("Content-Disposition", "attachment; filename=\"storico_aux_ac.csv\"");
  server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);   // attiva il transfer-encoding chunked
  server.send(200, "text/csv", "");

  char chunk[512];
  int n = 0;
  n = appendf(chunk, sizeof(chunk), n,
              "secondi,ambiente_C,esterna_C,target_C,compressore_C,batteria_interna_C,batteria_esterna_C,potenza_inverter_pct,power,defrost,connessione,modalita\n");

  uint16_t start = (historyCount < HISTORY_MAX_SAMPLES) ? 0 : historyHead;
  char ambBuf[8], outBuf[8], tgtBuf[8], compBuf[8], inbBuf[8], outbBuf[8];

  for (uint16_t i = 0; i < historyCount; i++) {
    uint16_t idx = (start + i) % HISTORY_MAX_SAMPLES;
    const HistorySample &s = history[idx];

    x10ToStr(s.ambientTempX10, ambBuf, sizeof(ambBuf));
    x10ToStr(s.outdoorTempX10, outBuf, sizeof(outBuf));
    x10ToStr(s.targetTempX10, tgtBuf, sizeof(tgtBuf));
    x10ToStr(s.compressorTempX10, compBuf, sizeof(compBuf));
    x10ToStr(s.inboundTempX10, inbBuf, sizeof(inbBuf));
    x10ToStr(s.outboundTempX10, outbBuf, sizeof(outbBuf));

    n = appendf(chunk, sizeof(chunk), n, "%lu,%s,%s,%s,%s,%s,%s,%u,%s,%s,%s,%s\n",
                (unsigned long)s.tSec, ambBuf, outBuf, tgtBuf, compBuf, inbBuf, outbBuf,
                s.inverterPower,
                (s.flags & 0x01) ? "ON" : "OFF",
                (s.flags & 0x02) ? "ON" : "OFF",
                (s.flags & 0x04) ? "ON" : "OFF",
                modeToString(s.modeRaw));

    // margine di sicurezza: se ci avviciniamo al limite del chunk, lo
    // inviamo e ripartiamo da zero prima della prossima riga.
    // Nota: sendContent(chunk) senza lunghezza esplicita e' voluto - sfrutta
    // la conversione implicita char* -> String (presente in tutte le
    // versioni del core ESP32), invece dell'overload sendContent(char*,
    // size_t) introdotto solo in versioni piu' recenti della libreria
    // WebServer. chunk e' sempre correttamente terminato con '\0' alla
    // posizione n grazie a vsnprintf dentro appendf, quindi la conversione
    // a String si ferma esattamente dove deve.
    if (n > (int)sizeof(chunk) - 80) {
      server.sendContent(chunk);
      n = 0;
    }
  }
  if (n > 0) {
    server.sendContent(chunk);
  }

  // Chiusura obbligatoria del flusso chunked: il client HTTP resta in
  // attesa del chunk finale di lunghezza zero (0\r\n\r\n) per sapere che la
  // risposta e' terminata. sendContent() imposta _chunked=false SOLO quando
  // gli si passa un contenuto di lunghezza 0 (vedi WebServer.cpp del core
  // ESP32) - non avviene automaticamente al ritorno dalla funzione handler.
  // Senza questa chiamata il browser resta appeso fino al timeout di rete.
  server.sendContent("");
}

void handleNotFound() {
#if DEBUG_LEVEL >= 2
  Serial.printf("[WEB] Richiesta non riconosciuta: %s -> redirect a / (captive portal)\n", server.uri().c_str());
#endif
  // Invece di rispondere 404, reindirizziamo alla dashboard: e' questo che fa
  // scattare il popup automatico "Accedi alla rete Wi-Fi" su iOS/Android
  // quando il telefono sonda pagine come /generate_204 o /hotspot-detect.html.
  char redirectUrl[40];
  snprintf(redirectUrl, sizeof(redirectUrl), "http://%s/", WiFi.softAPIP().toString().c_str());
  server.sendHeader("Location", redirectUrl, true);
  server.send(302, "text/plain", "");
}

// ============================================================================
// ==================================  SETUP  ==================================
// ============================================================================

void setup() {
  Serial.begin(DEBUG_BAUD);
  delay(300);
  Serial.println();
  Serial.println("========================================================");
  Serial.println("   AUX AC Standalone Monitor - avvio in corso...");
  Serial.println("========================================================");
  Serial.printf("[BOOT] Debug level: %d | Baud monitor: %d\n", DEBUG_LEVEL, DEBUG_BAUD);
  Serial.printf("[BOOT] Chip: %s | Core rev: %d | CPU freq: %d MHz\n",
                ESP.getChipModel(), ESP.getChipRevision(), ESP.getCpuFreqMHz());
  Serial.printf("[BOOT] Heap libero: %u byte\n", ESP.getFreeHeap());

  // --- Fase 1: storico dati in RAM ---
  Serial.println("[SETUP] Fase 1/5: inizializzazione storico dati...");
  historyStartMs = millis();
  lastHistorySampleMs = millis();
  Serial.printf("[SETUP]   Buffer per %u campioni (1 al minuto, ~%.1f ore), %u byte RAM statica\n",
                HISTORY_MAX_SAMPLES, HISTORY_MAX_SAMPLES / 60.0f, (unsigned)sizeof(history));

  // --- Fase 2: UART verso il climatizzatore ---
  Serial.println("[SETUP] Fase 2/5: inizializzazione UART verso il climatizzatore...");
  Serial.printf("[SETUP]   Pin RX2=%d TX2=%d, baud=%d, formato=8E1\n", AC_RX_PIN, AC_TX_PIN, AC_BAUD);
  pinMode(AC_RX_PIN, INPUT_PULLUP);
  ACSerial.begin(AC_BAUD, SERIAL_8E1, AC_RX_PIN, AC_TX_PIN);
  Serial.println("[SETUP]   UART2 avviata correttamente.");

  // --- Fase 3: Access Point WiFi ---
  Serial.println("[SETUP] Fase 3/5: avvio Access Point WiFi...");
  WiFi.mode(WIFI_AP);
  bool apOk = WiFi.softAP(AP_SSID, AP_PASSWORD);
  if (apOk) {
    Serial.println("[SETUP]   Access Point avviato correttamente.");
  } else {
    Serial.println("[SETUP]   ERRORE: avvio Access Point FALLITO!");
  }
  Serial.printf("[SETUP]   SSID: %s\n", AP_SSID);
  Serial.printf("[SETUP]   IP:   %s\n", WiFi.softAPIP().toString().c_str());
  Serial.printf("[SETUP]   MAC:  %s\n", WiFi.softAPmacAddress().c_str());

  // --- Fase 3: Captive portal (DNS) ---
  // Redirige qualunque dominio richiesto dal telefono verso la nostra dashboard,
  // cosi' su molti smartphone si apre da sola la pagina appena ci si connette
  // alla rete Wi-Fi (come nelle reti Wi-Fi di hotel/aeroporti).
  Serial.println("[SETUP] Fase 4/5: avvio Captive Portal (DNS)...");
  dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());
  Serial.printf("[SETUP]   DNS server avviato sulla porta %d (redirect universale)\n", DNS_PORT);

  // --- Fase 5: Web server ---
  Serial.println("[SETUP] Fase 5/5: avvio Web Server HTTP...");
  server.on("/", handleRoot);
  server.on("/api/status", handleApiStatus);
  server.on("/api/log", handleApiLog);
  server.on("/data.csv", handleDataCsv);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("[SETUP]   Web server avviato sulla porta 80.");
  Serial.println("[SETUP]   Rotte registrate: / , /api/status , /api/log , /data.csv");

  Serial.println("========================================================");
  Serial.println("   Avvio completato. In attesa di dati dal climatizzatore...");
  Serial.println("========================================================");
}

// ============================================================================
// ==================================  LOOP  ===================================
// ============================================================================

void loop() {
  dnsServer.processNextRequest();   // gestisce le richieste DNS del captive portal
  server.handleClient();
  pollUart();
  driveTx();
  driveHistoryLogging();
}
