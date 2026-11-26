#ifndef RODEOMESH_PROTOCOL_H
#define RODEOMESH_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

// ============================================================================
// RodeoMesh - Protocolo Binario LoRa (14 bytes) + Autenticacion + Deduplicacion
// Compatible con ESP8266 / ESP32 / STM32 / AVR (Arduino IDE y PlatformIO)
// ============================================================================

#define RODEOMESH_PROTO_VERSION 1
#define RODEOMESH_TTL_INIT      4
#define RODEOMESH_SYNC_WORD     0xA5      // Palabra privada para filtrar redes ajenas
#define RODEOMESH_FREQ_HZ       433000000L // Cambiar a 915000000L en banda 915 MHz
#define RODEOMESH_BW_HZ         125000L
#define RODEOMESH_CR_DENOM      5         // Coding Rate 4/5
#define RODEOMESH_SF_DEFAULT    9         // SF9: buen equilibrio alcance / tiempo en aire
#define RODEOMESH_TX_POWER_DBM  17        // 17 dBm seguro (hasta 20 dBm con PA_BOOST y buena fuente)

// Clave compartida de la estancia (64 bits) - CAMBIAR por establecimiento en produccion
#define RODEOMESH_FARM_KEY      0x9E3779B97F4A7C15ULL

// Tipos de paquete (3 bits en flags_ttl[7:5])
enum RodeoPktType : uint8_t {
    PKT_HEARTBEAT   = 0,  // Latido periodico de censo y salud
    PKT_ALARM       = 1,  // Alerta critica (activa Mesh de emergencia)
    PKT_ACK_STOP    = 2,  // Confirmacion del Gateway para frenar flooding Mesh
    PKT_REPEATER_HB = 3   // Telemetria de salud de antena repetidora solar
};

// Codigos de evento detectados en el borde (event_code)
enum RodeoEventCode : uint8_t {
    EVT_HEARTBEAT     = 0x00,
    EVT_AGITATION     = 0x01,  // Corrida / estres agudo individual
    EVT_NIGHT_HERDING = 0x02,  // Arreo / caminata sostenida anomala
    EVT_IMPACT_FALL   = 0x03,  // Impacto brusco (>3g) + cambio de inclinacion
    EVT_IMMOBILITY    = 0x04,  // Cese absoluto de micro-movimientos
    EVT_SLAUGHTER_SEQ = 0x05,  // Secuencia faena: Agitacion/Caida -> Inmovilidad total
    EVT_VEHICLE_VIB   = 0x06,  // Vibracion continua de traslado en camion
    EVT_TAMPER_CUT    = 0x07,  // Apertura del lazo conductor del collar (sabotaje)
    EVT_REPEATER_OK   = 0x10   // Estado normal de antena repetidora solar
};

// Trama binaria compacta de 14 bytes exactos
#pragma pack(push, 1)
typedef struct {
    uint8_t  flags_ttl;   // [7:5] Tipo | [4:2] TTL (0..7) | [1:0] Version
    uint16_t origin_id;   // ID unico del animal (1..59999) o repetidor (60000..65534)
    uint8_t  msg_seq;     // Secuencia rotativa 0..255 para deduplicacion Mesh
    uint8_t  event_code;  // RodeoEventCode
    uint8_t  battery_mv;  // (mV - 2000) / 10  (rango 2.00V..4.55V; o *4 para 12V en repetidor)
    uint16_t odba_avg;    // ODBA promedio en milli-g (en repetidor: contador de relays)
    int8_t   temp_c;      // Temperatura interna en °C (-128..127)
    uint8_t  last_rssi;   // |RSSI| del ultimo salto en dBm (0..255)
    uint32_t mic;         // Firma autenticada de 32 bits sobre campos inmutables
} cattle_packet_t;
#pragma pack(pop)

#if defined(__cplusplus) && (__cplusplus >= 201103L)
static_assert(sizeof(cattle_packet_t) == 14, "cattle_packet_t debe medir exactamente 14 bytes");
#endif

// --- Helpers de empaquetado de flags_ttl ---
static inline uint8_t rm_pack_flags(uint8_t type, uint8_t ttl, uint8_t ver = RODEOMESH_PROTO_VERSION) {
    return (uint8_t)(((type & 0x07) << 5) | ((ttl & 0x07) << 2) | (ver & 0x03));
}
static inline uint8_t rm_get_type(uint8_t flags_ttl) { return (flags_ttl >> 5) & 0x07; }
static inline uint8_t rm_get_ttl(uint8_t flags_ttl)  { return (flags_ttl >> 2) & 0x07; }
static inline uint8_t rm_get_ver(uint8_t flags_ttl)  { return flags_ttl & 0x03; }

static inline uint8_t rm_set_ttl(uint8_t flags_ttl, uint8_t new_ttl) {
    return (uint8_t)((flags_ttl & 0xE3) | ((new_ttl & 0x07) << 2));
}

// --- Codificacion compacta de bateria (2000 mV .. 4550 mV en pasos de 10 mV) ---
static inline uint8_t rm_encode_batt_mv(uint16_t mv) {
    if (mv <= 2000) return 0;
    uint16_t steps = (mv - 2000) / 10;
    return (steps > 255) ? 255 : (uint8_t)steps;
}
static inline uint16_t rm_decode_batt_mv(uint8_t enc) {
    return (uint16_t)(2000 + ((uint16_t)enc * 10));
}

// --- MIC liviano con clave (autentica campos INMUTABLES extremo-a-extremo) ---
// Excluye TTL y last_rssi para que los nodos Mesh puedan actualizar saltos sin romper la firma.
static inline uint32_t rm_compute_mic(const cattle_packet_t &pkt, uint64_t key = RODEOMESH_FARM_KEY) {
    uint64_t h = 0xCBF29CE484222325ULL ^ key;
    auto mix_byte = [&h](uint8_t b) {
        h ^= (uint64_t)b;
        h *= 0x100000001B3ULL;
    };

    mix_byte((uint8_t)((rm_get_type(pkt.flags_ttl) << 2) | rm_get_ver(pkt.flags_ttl)));
    mix_byte((uint8_t)(pkt.origin_id & 0xFF));
    mix_byte((uint8_t)((pkt.origin_id >> 8) & 0xFF));
    mix_byte(pkt.msg_seq);
    mix_byte(pkt.event_code);
    mix_byte(pkt.battery_mv);
    mix_byte((uint8_t)(pkt.odba_avg & 0xFF));
    mix_byte((uint8_t)((pkt.odba_avg >> 8) & 0xFF));
    mix_byte((uint8_t)pkt.temp_c);

    // Mezcla final tipo SplitMix64 para alta difusion en 32 bits
    h ^= (h >> 30);
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= (h >> 27);
    h *= 0x94D049BB133111EBULL;
    h ^= (h >> 31);
    return (uint32_t)(h & 0xFFFFFFFFULL);
}

static inline bool rm_verify_mic(const cattle_packet_t &pkt, uint64_t key = RODEOMESH_FARM_KEY) {
    return (rm_get_ver(pkt.flags_ttl) == RODEOMESH_PROTO_VERSION) &&
           (pkt.mic == rm_compute_mic(pkt, key));
}

// --- Nombres legibles para logs JSON ---
static inline const char* rm_pkt_type_name(uint8_t type) {
    switch (type) {
        case PKT_HEARTBEAT:   return "HEARTBEAT";
        case PKT_ALARM:       return "ALARM";
        case PKT_ACK_STOP:    return "ACK_STOP";
        case PKT_REPEATER_HB: return "REPEATER_HB";
        default:              return "UNKNOWN";
    }
}

static inline const char* rm_event_name(uint8_t code) {
    switch (code) {
        case EVT_HEARTBEAT:     return "HEARTBEAT";
        case EVT_AGITATION:     return "AGITATION";
        case EVT_NIGHT_HERDING: return "NIGHT_HERDING";
        case EVT_IMPACT_FALL:   return "IMPACT_FALL";
        case EVT_IMMOBILITY:    return "IMMOBILITY";
        case EVT_SLAUGHTER_SEQ: return "SLAUGHTER_SEQ";
        case EVT_VEHICLE_VIB:   return "VEHICLE_VIB";
        case EVT_TAMPER_CUT:    return "TAMPER_CUT";
        case EVT_REPEATER_OK:   return "REPEATER_OK";
        default:                return "UNKNOWN";
    }
}

// --- Cache circular de deduplicacion Mesh (Origin_ID + Msg_Seq + Tipo) ---
template <size_t CAPACITY>
class RodeoDedupCache {
public:
    struct Entry {
        uint16_t origin_id;
        uint8_t  msg_seq;
        uint8_t  pkt_type;
        uint32_t seen_ms;
        bool     used;
    };

    RodeoDedupCache() : head_(0) {
        memset(entries_, 0, sizeof(entries_));
    }

    bool hasSeen(uint16_t origin_id, uint8_t msg_seq, uint8_t pkt_type,
                 uint32_t now_ms, uint32_t expiry_ms = 60000UL) const {
        for (size_t i = 0; i < CAPACITY; i++) {
            if (!entries_[i].used) continue;
            if ((uint32_t)(now_ms - entries_[i].seen_ms) > expiry_ms) continue;
            if (entries_[i].origin_id == origin_id &&
                entries_[i].msg_seq   == msg_seq &&
                entries_[i].pkt_type  == pkt_type) {
                return true;
            }
        }
        return false;
    }

    void markSeen(uint16_t origin_id, uint8_t msg_seq, uint8_t pkt_type, uint32_t now_ms) {
        entries_[head_].origin_id = origin_id;
        entries_[head_].msg_seq   = msg_seq;
        entries_[head_].pkt_type  = pkt_type;
        entries_[head_].seen_ms   = now_ms;
        entries_[head_].used      = true;
        head_ = (head_ + 1) % CAPACITY;
    }

private:
    Entry  entries_[CAPACITY];
    size_t head_;
};

#endif // RODEOMESH_PROTOCOL_H
