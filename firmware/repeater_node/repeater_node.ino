#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <ESP8266WiFi.h>
#include "rodeomesh_protocol.h"

// ============================================================================
// RodeoMesh - Firmware Antena Repetidora Solar (Nodo Fijo en Molino / Poste Alto)
// ============================================================================
// Pinout verificado (NodeMCU / Wemos D1 Mini):
//   LoRa 433: SCK = D5, MISO = D6, MOSI = D7, NSS/CS = D8, RST = D0, DIO0 = libre
//   Bateria:  Divisor resistivo en A0 (opcional para monitorear bateria solar 12V)
// ============================================================================

#define REPEATER_ID              60001  // Rango reservado para repetidores: 60000..65534
#define LORA_CS_PIN              D8
#define LORA_RST_PIN             D0
#define BATTERY_ADC_PIN          A0
#define STATUS_LED_PIN           LED_BUILTIN

#define REPEATER_HB_INTERVAL_MS  60000UL // Reporte de salud del repetidor cada 60 s (demo)
#define RELAY_QUEUE_SIZE         4       // Hasta 4 paquetes simultaneos en cola de retransmision

// Factor de calibracion para divisor resistivo en A0 (ajustar segun resistencias usadas)
// Ejemplo: bateria 12.8V -> divisor 4.7:1 -> 2.72V en A0 (NodeMCU soporta hasta 3.3V en A0)
#define BATT_DIVIDER_SCALE       4.7f

struct RelaySlot {
    bool            active;
    cattle_packet_t pkt;
    uint32_t        send_at_ms;
};

static bool loraReady = false;
static uint8_t ownSeq = 0;
static uint16_t forwardedCount = 0;
static uint32_t lastHbMs = 0;

static RodeoDedupCache<64> dedupCache;
static RelaySlot relayQueue[RELAY_QUEUE_SIZE];

// Los repetidores fijos en altura tienen PRIORIDAD (backoff mas corto que las vacas)
uint32_t computeRepeaterBackoffMs(int rssiDbm, bool isAlarm) {
    int clamped = constrain(rssiDbm, -120, -40);
    int closeness = clamped + 120; // 0 (lejos) .. 80 (cerca)
    uint32_t base = (isAlarm ? 100UL : 180UL) + (uint32_t)closeness * 3UL; // 100..420 ms
    return base + (uint32_t)random(0, 80);
}

void cancelPendingFor(uint16_t origin_id, uint8_t msg_seq) {
    for (int i = 0; i < RELAY_QUEUE_SIZE; i++) {
        if (relayQueue[i].active &&
            relayQueue[i].pkt.origin_id == origin_id &&
            relayQueue[i].pkt.msg_seq   == msg_seq) {
            relayQueue[i].active = false;
        }
    }
}

bool enqueueRelay(const cattle_packet_t &pkt, uint32_t send_at_ms) {
    for (int i = 0; i < RELAY_QUEUE_SIZE; i++) {
        if (!relayQueue[i].active) {
            relayQueue[i].pkt        = pkt;
            relayQueue[i].send_at_ms = send_at_ms;
            relayQueue[i].active     = true;
            return true;
        }
    }
    return false;
}

void transmitLoRa(const cattle_packet_t &pkt, bool longPreamble) {
    if (!loraReady) return;
    digitalWrite(STATUS_LED_PIN, LOW);
    LoRa.setPreambleLength(longPreamble ? 32 : 8);
    LoRa.beginPacket();
    LoRa.write((const uint8_t*)&pkt, sizeof(cattle_packet_t));
    LoRa.endPacket();
    LoRa.setPreambleLength(8);
    LoRa.receive();
    digitalWrite(STATUS_LED_PIN, HIGH);
}

void sendRepeaterHeartbeat() {
    // Lectura aproximada de bateria (si A0 esta flotante en demo, reporta nominal)
    int raw = analogRead(BATTERY_ADC_PIN);
    uint16_t battMvScaled = (raw > 50)
        ? (uint16_t)(((float)raw / 1023.0f) * 3300.0f) // voltaje en mV en A0 (o multiplicar por BATT_DIVIDER_SCALE)
        : 3300;

    cattle_packet_t hb;
    hb.flags_ttl  = rm_pack_flags(PKT_REPEATER_HB, RODEOMESH_TTL_INIT);
    hb.origin_id  = REPEATER_ID;
    hb.msg_seq    = ++ownSeq;
    hb.event_code = EVT_REPEATER_OK;
    hb.battery_mv = rm_encode_batt_mv(battMvScaled);
    hb.odba_avg   = forwardedCount; // Cantidad acumulada de paquetes retransmitidos
    hb.temp_c     = 25;
    hb.last_rssi  = 0;
    hb.mic        = rm_compute_mic(hb);

    dedupCache.markSeen(hb.origin_id, hb.msg_seq, PKT_REPEATER_HB, millis());
    transmitLoRa(hb, false);

    Serial.print(F("{\"type\":\"REPEATER_HB\",\"repeater_id\":"));
    Serial.print(REPEATER_ID);
    Serial.print(F(",\"forwarded\":"));
    Serial.print(forwardedCount);
    Serial.println(F("}"));
}

void setup() {
    WiFi.mode(WIFI_OFF);
    WiFi.forceSleepBegin();
    delay(1);

    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, HIGH);
    memset(relayQueue, 0, sizeof(relayQueue));

    Serial.begin(115200);
    delay(200);
    randomSeed(ESP.getCycleCount() ^ REPEATER_ID);

    SPI.begin();
    LoRa.setPins(LORA_CS_PIN, LORA_RST_PIN, -1);
    if (LoRa.begin(RODEOMESH_FREQ_HZ)) {
        LoRa.setSpreadingFactor(RODEOMESH_SF_DEFAULT);
        LoRa.setSignalBandwidth(RODEOMESH_BW_HZ);
        LoRa.setCodingRate4(RODEOMESH_CR_DENOM);
        LoRa.setSyncWord(RODEOMESH_SYNC_WORD);
        LoRa.enableCrc();
        LoRa.setTxPower(RODEOMESH_TX_POWER_DBM, PA_OUTPUT_PA_BOOST_PIN);
        LoRa.receive();
        loraReady = true;
    }

    Serial.print(F("{\"type\":\"BOOT\",\"node\":\"REPEATER\",\"repeater_id\":"));
    Serial.print(REPEATER_ID);
    Serial.print(F(",\"lora_ok\":"));
    Serial.print(loraReady ? F("true") : F("false"));
    Serial.println(F("}"));

    lastHbMs = millis();
}

void loop() {
    uint32_t now = millis();

    // 1. Escuchar paquetes LoRa entrantes
    if (loraReady) {
        int packetSize = LoRa.parsePacket();
        if (packetSize == (int)sizeof(cattle_packet_t)) {
            cattle_packet_t rxPkt;
            LoRa.readBytes((uint8_t*)&rxPkt, sizeof(cattle_packet_t));
            int rssi = LoRa.packetRssi();

            if (rm_verify_mic(rxPkt)) {
                uint8_t ptype = rm_get_type(rxPkt.flags_ttl);
                uint8_t ttl   = rm_get_ttl(rxPkt.flags_ttl);

                if (ptype == PKT_ACK_STOP) {
                    // Frenar flooding pendiente y propagar ACK_STOP una vez mas hacia nodos lejanos
                    cancelPendingFor(rxPkt.origin_id, rxPkt.msg_seq);
                    if (ttl > 0 && !dedupCache.hasSeen(rxPkt.origin_id, rxPkt.msg_seq, PKT_ACK_STOP, now)) {
                        dedupCache.markSeen(rxPkt.origin_id, rxPkt.msg_seq, PKT_ACK_STOP, now);
                        rxPkt.flags_ttl = rm_set_ttl(rxPkt.flags_ttl, ttl - 1);
                        rxPkt.last_rssi = (uint8_t)constrain(-rssi, 0, 255);
                        enqueueRelay(rxPkt, now + 90UL + random(0, 60));
                    }
                } else {
                    // Si otro repetidor ya retransmitio este mismo paquete, cancelar mi copia pendiente
                    if (dedupCache.hasSeen(rxPkt.origin_id, rxPkt.msg_seq, ptype, now)) {
                        cancelPendingFor(rxPkt.origin_id, rxPkt.msg_seq);
                    } else if (ttl > 0 && rxPkt.origin_id != REPEATER_ID) {
                        dedupCache.markSeen(rxPkt.origin_id, rxPkt.msg_seq, ptype, now);

                        cattle_packet_t fwd = rxPkt;
                        fwd.flags_ttl = rm_set_ttl(rxPkt.flags_ttl, ttl - 1);
                        fwd.last_rssi = (uint8_t)constrain(-rssi, 0, 255);

                        bool isAlarm = (ptype == PKT_ALARM);
                        enqueueRelay(fwd, now + computeRepeaterBackoffMs(rssi, isAlarm));
                    }
                }
            }
        }
    }

    // 2. Despachar paquetes cuya ventana de backoff vencio
    for (int i = 0; i < RELAY_QUEUE_SIZE; i++) {
        if (relayQueue[i].active && (int32_t)(now - relayQueue[i].send_at_ms) >= 0) {
            relayQueue[i].active = false;
            bool isAlarm = (rm_get_type(relayQueue[i].pkt.flags_ttl) == PKT_ALARM);
            transmitLoRa(relayQueue[i].pkt, isAlarm);
            forwardedCount++;

            Serial.print(F("{\"type\":\"RELAY\",\"origin_id\":"));
            Serial.print(relayQueue[i].pkt.origin_id);
            Serial.print(F(",\"seq\":"));
            Serial.print(relayQueue[i].pkt.msg_seq);
            Serial.print(F(",\"new_ttl\":"));
            Serial.print(rm_get_ttl(relayQueue[i].pkt.flags_ttl));
            Serial.println(F("}"));
        }
    }

    // 3. Reporte periodico de salud del propio repetidor
    if ((uint32_t)(now - lastHbMs) >= REPEATER_HB_INTERVAL_MS) {
        lastHbMs = now;
        sendRepeaterHeartbeat();
    }

    yield();
}
