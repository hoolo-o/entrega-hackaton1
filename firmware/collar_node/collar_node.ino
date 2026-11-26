#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <LoRa.h>
#include <ESP8266WiFi.h>
#include <math.h>
#include "rodeomesh_protocol.h"

// ============================================================================
// RodeoMesh - Firmware Nodo Collar Bovino (ESP8266 + MPU6050 + LoRa 433 + Tamper)
// ============================================================================
// Pinout verificado (NodeMCU / Wemos D1 Mini):
//   MPU6050:  SDA = D2 (GPIO4), SCL = D1 (GPIO5), VCC = 3V3, GND = GND
//   LoRa 433: SCK = D5 (GPIO14), MISO = D6 (GPIO12), MOSI = D7 (GPIO13)
//             NSS/CS = D8 (GPIO15), RST = D0 (GPIO16), DIO0 = sin conectar (polling)
//   Tamper:   3V3 -> [10k] -> A0 -> [Lazo collar] -> GND
// ============================================================================

// --- Configuracion del Animal y Modo Demo ---
#define ANIMAL_ID                101   // Cambiar por cada collar fisico (101, 102, ...)
#define HACKATHON_DEMO_MODE      1     // 1 = umbrales rapidos para pitch en vivo | 0 = tiempos de campo real
#define DIRECT_SERIAL_FALLBACK   1     // 1 = imprime JSON por USB (Plan B si hay interferencia RF en auditorio)
#define ENABLE_EMERGENCY_RELAY   1     // 1 = el collar tambien actua como nodo Mesh ante alarmas vecinas

// --- Pines Hardware ---
#define LORA_CS_PIN              D8    // GPIO15
#define LORA_RST_PIN             D0    // GPIO16
#define I2C_SDA_PIN              D2    // GPIO4
#define I2C_SCL_PIN              D1    // GPIO5
#define TAMPER_ADC_PIN           A0
#define STATUS_LED_PIN           LED_BUILTIN

// --- Configuracion MPU6050 ---
#define MPU6050_ADDR             0x68
#define SAMPLE_RATE_HZ           20
#define SAMPLE_PERIOD_MS         (1000 / SAMPLE_RATE_HZ)

#if HACKATHON_DEMO_MODE
  #define WINDOW_SAMPLES             40        // Ventana de 2 segundos (respuesta rapida en escenario)
  #define HEARTBEAT_INTERVAL_MS      15000UL   // Latido cada 15 s para demo viva
  #define NIGHT_HERDING_WINDOWS      4         // 8 segundos de caminata continua -> Arreo
  #define IMMOBILITY_FAST_WINDOWS    3         // 6 s inmovil tras agitacion/caida -> Posible Faena
  #define IMMOBILITY_SLOW_WINDOWS    10        // 20 s inmovil absoluta sin evento previo -> Alerta
  #define AGITATION_COOLDOWN_MS      8000UL
#else
  #define WINDOW_SAMPLES             100       // Ventana de 5 segundos (campo real)
  #define HEARTBEAT_INTERVAL_MS      1800000UL // Latido cada 30 minutos
  #define NIGHT_HERDING_WINDOWS      36        // 3 minutos de arreo continuo
  #define IMMOBILITY_FAST_WINDOWS    36        // 3 minutos inmovil tras corrida/caida -> Faena
  #define IMMOBILITY_SLOW_WINDOWS    240       // 20 minutos inmovil absoluta -> Muerte / Collar caido
  #define AGITATION_COOLDOWN_MS      30000UL
#endif

// --- Umbrales Biomecanicos (en milli-g, rango MPU6050 +-8g = 4096 LSB/g) ---
#define ODBA_IMMOBILE_MAX_MG     22     // Solo ruido termico del sensor (~0 movimiento)
#define ODBA_WALK_MIN_MG         180    // Caminata / pastoreo activo sostenido
#define ODBA_RUN_MIN_MG          550    // Corrida / estampida / lucha
#define IMPACT_PEAK_MG           2800   // Pico brusco (>2.8g: derribo, golpe o salto violento)
#define TILT_FALL_DEG            60.0f  // Desviacion de postura >60 grados respecto a calibracion
#define VEHICLE_ZCR_MIN          10     // Cruces por cero continuos en Z (vibracion motor/camion)
#define TAMPER_OPEN_ADC_THRESH   600    // A0 > 600 indica lazo abierto (collar cortado)

// --- Estados de la Maquina de Estados (FSM) ---
enum CollarState : uint8_t {
    STATE_NORMAL = 0,
    STATE_WALKING,
    STATE_AGITATED,
    STATE_FALLEN,
    STATE_IMMOBILE,
    STATE_TAMPERED
};

// --- Cola de Retransmision Mesh (Backoff inverso al RSSI) ---
struct PendingRelay {
    bool            active;
    cattle_packet_t pkt;
    uint32_t        send_at_ms;
};

// --- Variables Globales ---
static bool loraReady = false;
static bool mpuReady  = false;
static uint8_t msgSeq = 0;

static CollarState currentState = STATE_NORMAL;
static uint32_t lastSampleMs    = 0;
static uint32_t lastHeartbeatMs = 0;
static uint32_t lastAgitationMs = 0;
static uint32_t recentTraumaMs  = 0;  // Marca tiempo de ultima agitacion o caida fuerte

static uint16_t walkWindowsCount     = 0;
static uint16_t immobileWindowsCount = 0;
static uint8_t  tamperHighSamples    = 0;
static bool     tamperAlertSent      = false;

// Vector de gravedad calibrado al encender (postura normal erguida del collar)
static float calGx = 0.0f, calGy = 0.0f, calGz = 1000.0f;

// Buffer de ventana de acelerometria (en milli-g)
static int16_t bufX[WINDOW_SAMPLES];
static int16_t bufY[WINDOW_SAMPLES];
static int16_t bufZ[WINDOW_SAMPLES];
static uint16_t sampleIdx = 0;
static int8_t   lastTempC = 25;
static uint16_t lastOdbaMg = 0;

// Mesh
static RodeoDedupCache<32> dedupCache;
static PendingRelay pendingRelay = {false, {}, 0};

// ============================================================================
// Driver liviano MPU6050 por I2C (sin librerias externas, giroscopio apagado)
// ============================================================================
bool mpuWriteReg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(reg);
    Wire.write(val);
    return (Wire.endTransmission() == 0);
}

bool mpuInit() {
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    Wire.setClock(400000);
    delay(50);

    // 1. Despertar MPU6050 (oscilador interno, sensor de temperatura activo)
    if (!mpuWriteReg(0x6B, 0x00)) return false;
    delay(20);
    // 2. Apagar los 3 ejes del giroscopio (STBY_XG/YG/ZG = 1) para ahorrar ~3 mA
    if (!mpuWriteReg(0x6C, 0x07)) return false;
    // 3. Filtro pasa-bajos DLPF ~21 Hz (elimina vibracion parasita de alta frecuencia)
    if (!mpuWriteReg(0x1A, 0x04)) return false;
    // 4. Escala acelerometro +-8g (4096 LSB/g) para no saturar en corridas/impactos
    if (!mpuWriteReg(0x1C, 0x10)) return false;

    return true;
}

bool mpuReadAccelAndTemp(int16_t &ax_mg, int16_t &ay_mg, int16_t &az_mg, int8_t &temp_c) {
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x3B); // ACCEL_XOUT_H
    if (Wire.endTransmission(false) != 0) return false;

    uint8_t count = Wire.requestFrom(MPU6050_ADDR, 8);
    if (count < 8) return false;

    int16_t rawAx = (int16_t)((Wire.read() << 8) | Wire.read());
    int16_t rawAy = (int16_t)((Wire.read() << 8) | Wire.read());
    int16_t rawAz = (int16_t)((Wire.read() << 8) | Wire.read());
    int16_t rawT  = (int16_t)((Wire.read() << 8) | Wire.read());

    // Conversion a milli-g (+-8g => 4096 LSB/g)
    ax_mg = (int16_t)(((int32_t)rawAx * 1000L) / 4096L);
    ay_mg = (int16_t)(((int32_t)rawAy * 1000L) / 4096L);
    az_mg = (int16_t)(((int32_t)rawAz * 1000L) / 4096L);

    float tc = ((float)rawT / 340.0f) + 36.53f;
    temp_c = (int8_t)constrain((int)lroundf(tc), -40, 85);
    return true;
}

void calibrateRestingPosture() {
    if (!mpuReady) return;
    long sx = 0, sy = 0, sz = 0;
    int valid = 0;
    for (int i = 0; i < 25; i++) {
        int16_t ax, ay, az;
        int8_t tc;
        if (mpuReadAccelAndTemp(ax, ay, az, tc)) {
            sx += ax; sy += ay; sz += az;
            valid++;
        }
        delay(20);
        yield();
    }
    if (valid > 0) {
        calGx = (float)sx / valid;
        calGy = (float)sy / valid;
        calGz = (float)sz / valid;
    }
}

// ============================================================================
// Transmision LoRa + Fallback Serial JSON (Plan B para escenario)
// ============================================================================
void emitSerialFallbackJson(const cattle_packet_t &pkt, const char* sourceTag) {
#if DIRECT_SERIAL_FALLBACK
    Serial.print(F("{\"type\":\""));
    Serial.print(rm_pkt_type_name(rm_get_type(pkt.flags_ttl)));
    Serial.print(F("\",\"origin_id\":"));
    Serial.print(pkt.origin_id);
    Serial.print(F(",\"seq\":"));
    Serial.print(pkt.msg_seq);
    Serial.print(F(",\"event\":\""));
    Serial.print(rm_event_name(pkt.event_code));
    Serial.print(F("\",\"event_code\":"));
    Serial.print(pkt.event_code);
    Serial.print(F(",\"ttl\":"));
    Serial.print(rm_get_ttl(pkt.flags_ttl));
    Serial.print(F(",\"hops\":"));
    Serial.print(RODEOMESH_TTL_INIT - rm_get_ttl(pkt.flags_ttl));
    Serial.print(F(",\"battery_mv\":"));
    Serial.print(rm_decode_batt_mv(pkt.battery_mv));
    Serial.print(F(",\"odba_mg\":"));
    Serial.print(pkt.odba_avg);
    Serial.print(F(",\"temp_c\":"));
    Serial.print(pkt.temp_c);
    Serial.print(F(",\"rssi\":0,\"snr\":0,\"source\":\""));
    Serial.print(sourceTag);
    Serial.print(F("\",\"ts_ms\":"));
    Serial.print(millis());
    Serial.println(F("}"));
#endif
}

void transmitPacket(cattle_packet_t &pkt, bool isAlarm) {
    // Asegurar firma valida antes de emitir
    pkt.mic = rm_compute_mic(pkt);
    dedupCache.markSeen(pkt.origin_id, pkt.msg_seq, rm_get_type(pkt.flags_ttl), millis());

    digitalWrite(STATUS_LED_PIN, LOW); // LED encendido (activo bajo en ESP8266)
    if (loraReady) {
        // Preambulo ligeramente mayor en alarmas para facilitar deteccion CAD en nodos vecinos
        LoRa.setPreambleLength(isAlarm ? 32 : 8);
        LoRa.beginPacket();
        LoRa.write((const uint8_t*)&pkt, sizeof(cattle_packet_t));
        LoRa.endPacket();
        LoRa.setPreambleLength(8);
        LoRa.receive(); // Volver inmediatamente a RX para recibir ACK_STOP o alertas vecinas
    }
    emitSerialFallbackJson(pkt, loraReady ? "collar_lora_tx" : "collar_serial_only");
    digitalWrite(STATUS_LED_PIN, HIGH);
}

void sendOwnEvent(RodeoPktType type, RodeoEventCode evt, uint16_t odba_mg) {
    cattle_packet_t pkt;
    pkt.flags_ttl  = rm_pack_flags(type, RODEOMESH_TTL_INIT);
    pkt.origin_id  = ANIMAL_ID;
    pkt.msg_seq    = ++msgSeq;
    pkt.event_code = evt;
    pkt.battery_mv = rm_encode_batt_mv(3300); // A0 usado por Tamper; en STM32 se lee VREFINT
    pkt.odba_avg   = odba_mg;
    pkt.temp_c     = lastTempC;
    pkt.last_rssi  = 0;
    pkt.mic        = 0;

    transmitPacket(pkt, (type == PKT_ALARM));
}

// ============================================================================
// Motor Mesh de Emergencia (Recepcion + Supresion + Backoff inverso al RSSI)
// ============================================================================
uint32_t computeRssiInverseBackoffMs(int rssiDbm) {
    // RSSI tipico: -120 dBm (muy lejos) .. -40 dBm (muy cerca)
    // Mas lejos (RSSI menor) => espera MENOS tiempo y retransmite primero
    int clamped = constrain(rssiDbm, -120, -40);
    int closeness = clamped + 120; // 0 (lejos) .. 80 (cerca)
    uint32_t base = 400UL + (uint32_t)closeness * 12UL; // 400 ms .. 1360 ms (mas lento que repetidores fijos)
    uint32_t jitter = (uint32_t)random(0, 150);
    return base + jitter;
}

void pollLoRaMesh() {
    if (!loraReady) return;
    uint32_t now = millis();

    int packetSize = LoRa.parsePacket();
    if (packetSize == (int)sizeof(cattle_packet_t)) {
        cattle_packet_t rxPkt;
        LoRa.readBytes((uint8_t*)&rxPkt, sizeof(cattle_packet_t));
        int rssi = LoRa.packetRssi();

        if (rm_verify_mic(rxPkt)) {
            uint8_t ptype = rm_get_type(rxPkt.flags_ttl);
            uint8_t ttl   = rm_get_ttl(rxPkt.flags_ttl);

            // 1. Si llega ACK_STOP, cancelar retransmision pendiente del mismo evento
            if (ptype == PKT_ACK_STOP) {
                if (pendingRelay.active &&
                    pendingRelay.pkt.origin_id == rxPkt.origin_id &&
                    pendingRelay.pkt.msg_seq   == rxPkt.msg_seq) {
                    pendingRelay.active = false;
                }
                dedupCache.markSeen(rxPkt.origin_id, rxPkt.msg_seq, PKT_ALARM, now);
                return;
            }

            // 2. Supresion de duplicados: si escucho a otro vecino ya retransmitiendo lo que yo iba a mandar
            if (pendingRelay.active &&
                pendingRelay.pkt.origin_id == rxPkt.origin_id &&
                pendingRelay.pkt.msg_seq   == rxPkt.msg_seq) {
                pendingRelay.active = false;
                return;
            }

#if ENABLE_EMERGENCY_RELAY
            // 3. El collar solo hace Mesh ante ALARMAS de vecinos (nunca heartbeats para ahorrar energia)
            if (ptype == PKT_ALARM &&
                rxPkt.origin_id != ANIMAL_ID &&
                ttl > 0 &&
                !dedupCache.hasSeen(rxPkt.origin_id, rxPkt.msg_seq, ptype, now)) {

                dedupCache.markSeen(rxPkt.origin_id, rxPkt.msg_seq, ptype, now);

                // Programar relay con backoff inverso al RSSI
                pendingRelay.pkt = rxPkt;
                pendingRelay.pkt.flags_ttl = rm_set_ttl(rxPkt.flags_ttl, ttl - 1);
                pendingRelay.pkt.last_rssi = (uint8_t)constrain(-rssi, 0, 255);
                pendingRelay.send_at_ms    = now + computeRssiInverseBackoffMs(rssi);
                pendingRelay.active        = true;
            }
#endif
        }
    }

    // Ejecutar retransmision si vencio el backoff sin ser suprimida por otro nodo
    if (pendingRelay.active && (int32_t)(now - pendingRelay.send_at_ms) >= 0) {
        pendingRelay.active = false;
        transmitPacket(pendingRelay.pkt, true);
    }
}

// ============================================================================
// Procesamiento de Ventana de Acelerometria + Maquina de Estados (FSM)
// ============================================================================
void processMotionWindow() {
    uint32_t now = millis();

    // 1. Medias por eje (estimacion del vector gravedad en la ventana)
    int32_t sumX = 0, sumY = 0, sumZ = 0;
    for (uint16_t i = 0; i < WINDOW_SAMPLES; i++) {
        sumX += bufX[i];
        sumY += bufY[i];
        sumZ += bufZ[i];
    }
    int16_t meanX = (int16_t)(sumX / WINDOW_SAMPLES);
    int16_t meanY = (int16_t)(sumY / WINDOW_SAMPLES);
    int16_t meanZ = (int16_t)(sumZ / WINDOW_SAMPLES);

    // 2. ODBA, Pico de impacto y Cruces por cero en Z (vibracion vehicular)
    uint32_t odbaAcc = 0;
    uint16_t peakMg  = 0;
    uint16_t zCrossings = 0;
    int8_t   prevZSign  = 0;

    for (uint16_t i = 0; i < WINDOW_SAMPLES; i++) {
        int16_t dx = bufX[i] - meanX;
        int16_t dy = bufY[i] - meanY;
        int16_t dz = bufZ[i] - meanZ;
        odbaAcc += (uint32_t)(abs(dx) + abs(dy) + abs(dz));

        float mag = sqrtf((float)bufX[i]*bufX[i] + (float)bufY[i]*bufY[i] + (float)bufZ[i]*bufZ[i]);
        if ((uint16_t)mag > peakMg) peakMg = (uint16_t)mag;

        if (dz > 120) {
            if (prevZSign < 0) zCrossings++;
            prevZSign = 1;
        } else if (dz < -120) {
            if (prevZSign > 0) zCrossings++;
            prevZSign = -1;
        }
    }

    uint16_t odbaMg = (uint16_t)(odbaAcc / WINDOW_SAMPLES);
    lastOdbaMg = odbaMg;

    // 3. Angulo de inclinacion respecto a la postura normal calibrada
    float dot = (float)meanX * calGx + (float)meanY * calGy + (float)meanZ * calGz;
    float normM = sqrtf((float)meanX*meanX + (float)meanY*meanY + (float)meanZ*meanZ);
    float normC = sqrtf(calGx*calGx + calGy*calGy + calGz*calGz);
    float tiltDeg = 0.0f;
    if (normM > 100.0f && normC > 100.0f) {
        float cosA = constrain(dot / (normM * normC), -1.0f, 1.0f);
        tiltDeg = acosf(cosA) * 57.2958f;
    }

    // 4. Evaluacion de Maquina de Estados (FSM)
    // Caso A: Impacto severo + caida/decubito lateral
    if (peakMg >= IMPACT_PEAK_MG && tiltDeg >= TILT_FALL_DEG) {
        currentState = STATE_FALLEN;
        recentTraumaMs = now;
        immobileWindowsCount = 0;
        walkWindowsCount = 0;
        sendOwnEvent(PKT_ALARM, EVT_IMPACT_FALL, odbaMg);
        return;
    }

    // Caso B: Corrida / Estampida / Lucha
    if (odbaMg >= ODBA_RUN_MIN_MG) {
        currentState = STATE_AGITATED;
        recentTraumaMs = now;
        immobileWindowsCount = 0;
        walkWindowsCount++;
        if ((uint32_t)(now - lastAgitationMs) >= AGITATION_COOLDOWN_MS) {
            lastAgitationMs = now;
            // Se envia como ALARM para correlacion colectiva inmediata en el Gateway
            sendOwnEvent(PKT_ALARM, EVT_AGITATION, odbaMg);
        }
        return;
    }

    // Caso C: Vibracion vehicular sostenida (camion jaula: alta frecuencia en Z sin grandes impactos)
    if (zCrossings >= VEHICLE_ZCR_MIN && odbaMg >= 120 && odbaMg < ODBA_RUN_MIN_MG && peakMg < 2200) {
        walkWindowsCount++;
        if (walkWindowsCount >= 2) {
            sendOwnEvent(PKT_ALARM, EVT_VEHICLE_VIB, odbaMg);
            walkWindowsCount = 0;
        }
        return;
    }

    // Caso D: Caminata / Arreo sostenido
    if (odbaMg >= ODBA_WALK_MIN_MG) {
        currentState = STATE_WALKING;
        immobileWindowsCount = 0;
        walkWindowsCount++;
        if (walkWindowsCount >= NIGHT_HERDING_WINDOWS) {
            sendOwnEvent(PKT_ALARM, EVT_NIGHT_HERDING, odbaMg);
            walkWindowsCount = 0;
        }
        return;
    }

    // Caso E: Inmovilidad absoluta (varianza practicamente cero)
    if (odbaMg <= ODBA_IMMOBILE_MAX_MG) {
        walkWindowsCount = 0;
        immobileWindowsCount++;

        bool hadRecentTrauma = (recentTraumaMs > 0) &&
                               ((uint32_t)(now - recentTraumaMs) < (HACKATHON_DEMO_MODE ? 60000UL : 600000UL));

        if (hadRecentTrauma && immobileWindowsCount == IMMOBILITY_FAST_WINDOWS) {
            currentState = STATE_IMMOBILE;
            sendOwnEvent(PKT_ALARM, EVT_SLAUGHTER_SEQ, odbaMg);
        } else if (!hadRecentTrauma && immobileWindowsCount == IMMOBILITY_SLOW_WINDOWS) {
            currentState = STATE_IMMOBILE;
            sendOwnEvent(PKT_ALARM, EVT_IMMOBILITY, odbaMg);
        }
        return;
    }

    // Caso F: Pastoreo tranquilo / rumia normal
    currentState = STATE_NORMAL;
    walkWindowsCount = 0;
    immobileWindowsCount = 0;
}

// ============================================================================
// Chequeo Rapido de Lazo Anti-Sabotaje (Tamper en A0 con debounce)
// ============================================================================
void checkTamperLoop() {
    int adcVal = analogRead(TAMPER_ADC_PIN);
    if (adcVal >= TAMPER_OPEN_ADC_THRESH) {
        if (tamperHighSamples < 5) tamperHighSamples++;
        if (tamperHighSamples >= 3 && !tamperAlertSent) {
            tamperAlertSent = true;
            currentState = STATE_TAMPERED;
            // Rafaga doble separada por 350 ms para maximizar probabilidad de entrega
            sendOwnEvent(PKT_ALARM, EVT_TAMPER_CUT, lastOdbaMg);
            delay(350);
            sendOwnEvent(PKT_ALARM, EVT_TAMPER_CUT, lastOdbaMg);
        }
    } else {
        tamperHighSamples = 0;
        tamperAlertSent = false; // Permite re-testear en vivo durante el pitch
    }
}

// ============================================================================
// Setup y Loop Principal
// ============================================================================
void setup() {
    // 1. Apagar WiFi inmediatamente para reducir consumo y ruido RF
    WiFi.mode(WIFI_OFF);
    WiFi.forceSleepBegin();
    delay(1);

    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, HIGH);

    Serial.begin(115200);
    delay(200);
    randomSeed(ESP.getCycleCount() ^ ANIMAL_ID);

    // 2. Inicializar MPU6050
    mpuReady = mpuInit();
    if (mpuReady) {
        calibrateRestingPosture();
    }

    // 3. Inicializar LoRa 433 MHz en modo polling (DIO0 = -1)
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

    Serial.print(F("{\"type\":\"BOOT\",\"node\":\"COLLAR\",\"animal_id\":"));
    Serial.print(ANIMAL_ID);
    Serial.print(F(",\"mpu_ok\":"));
    Serial.print(mpuReady ? F("true") : F("false"));
    Serial.print(F(",\"lora_ok\":"));
    Serial.print(loraReady ? F("true") : F("false"));
    Serial.println(F("}"));

    // Primer latido inmediato al encender para aparecer en el Dashboard
    sendOwnEvent(PKT_HEARTBEAT, EVT_HEARTBEAT, 0);
    lastHeartbeatMs = millis();
}

void loop() {
    uint32_t now = millis();

    // 1. Atender recepcion LoRa y cola de relay Mesh sin bloquear
    pollLoRaMesh();

    // 2. Muestrear acelerometro y lazo Tamper a 20 Hz
    if ((uint32_t)(now - lastSampleMs) >= SAMPLE_PERIOD_MS) {
        lastSampleMs = now;

        checkTamperLoop();

        if (mpuReady) {
            int16_t ax, ay, az;
            int8_t tc;
            if (mpuReadAccelAndTemp(ax, ay, az, tc)) {
                bufX[sampleIdx] = ax;
                bufY[sampleIdx] = ay;
                bufZ[sampleIdx] = az;
                lastTempC = tc;
                sampleIdx++;

                if (sampleIdx >= WINDOW_SAMPLES) {
                    sampleIdx = 0;
                    processMotionWindow();
                }
            }
        }
    }

    // 3. Latido periodico de censo (Heartbeat)
    if ((uint32_t)(now - lastHeartbeatMs) >= HEARTBEAT_INTERVAL_MS) {
        lastHeartbeatMs = now;
        sendOwnEvent(PKT_HEARTBEAT, EVT_HEARTBEAT, lastOdbaMg);
    }

    yield(); // Alimentar watchdog del ESP8266
}
