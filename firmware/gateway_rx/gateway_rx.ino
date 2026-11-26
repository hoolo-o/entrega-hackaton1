#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <ESP8266WiFi.h>
#include "rodeomesh_protocol.h"

// ============================================================================
// RodeoMesh - Firmware Antena Base / Gateway del Casco (LoRa 433 -> JSON Serial)
// ============================================================================
// Pinout verificado (NodeMCU / Wemos D1 Mini):
//   LoRa 433: SCK = D5, MISO = D6, MOSI = D7, NSS/CS = D8, RST = D0, DIO0 = libre
//   USB:      Conectado a PC / Raspberry Pi a 115200 baudios (1 linea JSON por paquete)
// ============================================================================

#define LORA_CS_PIN        D8
#define LORA_RST_PIN       D0
#define STATUS_LED_PIN     LED_BUILTIN
#define SEND_ACK_STOP      1     // 1 = emite ACK_STOP al recibir ALARM para frenar flooding Mesh

static bool loraReady     = false;
static uint32_t rxValid   = 0;
static uint32_t rxBadMic  = 0;
static uint32_t rxBadLen  = 0;

static RodeoDedupCache<64> dedupCache;

void sendAckStop(uint16_t origin_id, uint8_t msg_seq) {
#if SEND_ACK_STOP
    if (!loraReady) return;
    delay(80); // Ventana breve para que el emisor vuelva a modo RX

    cattle_packet_t ack;
    ack.flags_ttl  = rm_pack_flags(PKT_ACK_STOP, 2); // Hasta 2 saltos inversos
    ack.origin_id  = origin_id;
    ack.msg_seq    = msg_seq;
    ack.event_code = EVT_HEARTBEAT;
    ack.battery_mv = 0;
    ack.odba_avg   = 0;
    ack.temp_c     = 0;
    ack.last_rssi  = 0;
    ack.mic        = rm_compute_mic(ack);

    LoRa.beginPacket();
    LoRa.write((const uint8_t*)&ack, sizeof(cattle_packet_t));
    LoRa.endPacket();
    LoRa.receive();
#endif
}

void emitJsonToBackend(const cattle_packet_t &pkt, int rssi, float snr, bool isDuplicate) {
    uint8_t ptype = rm_get_type(pkt.flags_ttl);
    uint8_t ttl   = rm_get_ttl(pkt.flags_ttl);
    uint8_t hops  = (ttl <= RODEOMESH_TTL_INIT) ? (RODEOMESH_TTL_INIT - ttl) : 0;

    Serial.print(F("{\"type\":\""));
    Serial.print(rm_pkt_type_name(ptype));
    Serial.print(F("\",\"origin_id\":"));
    Serial.print(pkt.origin_id);
    Serial.print(F(",\"seq\":"));
    Serial.print(pkt.msg_seq);
    Serial.print(F(",\"event\":\""));
    Serial.print(rm_event_name(pkt.event_code));
    Serial.print(F("\",\"event_code\":"));
    Serial.print(pkt.event_code);
    Serial.print(F(",\"ttl\":"));
    Serial.print(ttl);
    Serial.print(F(",\"hops\":"));
    Serial.print(hops);
    Serial.print(F(",\"battery_mv\":"));
    Serial.print(rm_decode_batt_mv(pkt.battery_mv));
    Serial.print(F(",\"odba_mg\":"));
    Serial.print(pkt.odba_avg);
    Serial.print(F(",\"temp_c\":"));
    Serial.print(pkt.temp_c);
    Serial.print(F(",\"rssi\":"));
    Serial.print(rssi);
    Serial.print(F(",\"snr\":"));
    Serial.print(snr, 1);
    Serial.print(F(",\"last_hop_rssi\":"));
    Serial.print(-(int)pkt.last_rssi);
    Serial.print(F(",\"duplicate\":"));
    Serial.print(isDuplicate ? F("true") : F("false"));
    Serial.print(F(",\"ts_ms\":"));
    Serial.print(millis());
    Serial.println(F("}"));
}

void handleSerialCommands() {
    if (!Serial.available()) return;
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.equalsIgnoreCase("PING") || cmd.equalsIgnoreCase("STATUS")) {
        Serial.print(F("{\"type\":\"GATEWAY_STATUS\",\"lora_ok\":"));
        Serial.print(loraReady ? F("true") : F("false"));
        Serial.print(F(",\"rx_valid\":"));
        Serial.print(rxValid);
        Serial.print(F(",\"rx_bad_mic\":"));
        Serial.print(rxBadMic);
        Serial.print(F(",\"rx_bad_len\":"));
        Serial.print(rxBadLen);
        Serial.print(F(",\"uptime_ms\":"));
        Serial.print(millis());
        Serial.println(F("}"));
    }
}

void setup() {
    WiFi.mode(WIFI_OFF);
    WiFi.forceSleepBegin();
    delay(1);

    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, HIGH);

    Serial.begin(115200);
    delay(200);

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

    Serial.print(F("{\"type\":\"BOOT\",\"node\":\"GATEWAY\",\"lora_ok\":"));
    Serial.print(loraReady ? F("true") : F("false"));
    Serial.println(F("}"));
}

void loop() {
    handleSerialCommands();

    if (loraReady) {
        int packetSize = LoRa.parsePacket();
        if (packetSize > 0) {
            if (packetSize != (int)sizeof(cattle_packet_t)) {
                rxBadLen++;
                while (LoRa.available()) LoRa.read();
            } else {
                cattle_packet_t rxPkt;
                LoRa.readBytes((uint8_t*)&rxPkt, sizeof(cattle_packet_t));
                int rssi  = LoRa.packetRssi();
                float snr = LoRa.packetSnr();

                if (!rm_verify_mic(rxPkt)) {
                    rxBadMic++;
                } else {
                    rxValid++;
                    digitalWrite(STATUS_LED_PIN, LOW);

                    uint32_t now  = millis();
                    uint8_t ptype = rm_get_type(rxPkt.flags_ttl);
                    bool dup      = dedupCache.hasSeen(rxPkt.origin_id, rxPkt.msg_seq, ptype, now);

                    if (!dup) {
                        dedupCache.markSeen(rxPkt.origin_id, rxPkt.msg_seq, ptype, now);
                    }

                    // Ignorar ecos de ACK_STOP en el tablero; reportar todo lo demas
                    if (ptype != PKT_ACK_STOP) {
                        emitJsonToBackend(rxPkt, rssi, snr, dup);
                    }

                    // Si es alarma nueva, emitir ACK_STOP para detener la cascada Mesh
                    if (ptype == PKT_ALARM && !dup) {
                        sendAckStop(rxPkt.origin_id, rxPkt.msg_seq);
                    }

                    digitalWrite(STATUS_LED_PIN, HIGH);
                }
            }
        }
    }

    yield();
}
