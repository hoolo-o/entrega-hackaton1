# Especificación del Paquete Binario LoRa y Protocolo Mesh

Para minimizar el tiempo en el aire (*Time-on-Air*), el consumo energético y las colisiones, el enlace LoRa utiliza **tramas binarias empaquetadas de 14 bytes** (nunca texto ni JSON).

---

## 1. Estructura de Trama (14 bytes)

```c
#include <stdint.h>

typedef struct __attribute__((packed)) {
    uint8_t  flags_ttl;    // [7:5] Tipo (HB/ALARM/ACK) | [4:2] TTL (0..7) | [1:0] Versión
    uint16_t origin_id;    // ID único del animal (hasta 65,535 cabezas)
    uint8_t  msg_seq;      // Secuencia rotativa (0..255) para deduplicación Mesh
    uint8_t  event_code;   // Código de evento detectado en el borde
    uint8_t  battery_mv;   // Voltaje codificado: (mV - 2000) / 10 (rango 2.00V - 4.55V)
    uint16_t odba_avg;     // Aceleración dinámica corporal promedio (milli-g)
    int8_t   temp_c;       // Temperatura interna del sensor (°C)
    uint8_t  last_rssi;    // RSSI del salto previo (valor absoluto en dBm)
    uint32_t mic;          // Firma corta de 32 bits con clave (solo campos inmutables: excluye TTL y last_rssi)
} cattle_packet_t;         // Total: 14 bytes (~370 ms en SF10 / BW 125 kHz)
```

> **Nota de integridad extremo-a-extremo:** El campo `mic` autentica los campos inmutables (`tipo`, `version`, `origin_id`, `msg_seq`, `event_code`, `battery_mv`, `odba_avg`, `temp_c`) junto a la clave secreta de la estancia (`RODEOMESH_FARM_KEY`). Al excluir `TTL` y `last_rssi`, los nodos Mesh y repetidores pueden decrementar el `TTL` y actualizar la señal del salto sin romper la firma original.

---

## 2. Códigos de Evento (`event_code`)

| Código | Constante | Descripción | Prioridad |
| :---: | :--- | :--- | :--- |
| `0x00` | `EVT_HEARTBEAT` | Reporte periódico de estado y presencia (censo) | Normal |
| `0x01` | `EVT_AGITATION` | Corrida / estrés agudo individual (ODBA alto > 15 s) | Media (correlaciona en Gateway) |
| `0x02` | `EVT_NIGHT_HERDING` | Caminata/trote sostenido en horario nocturno (> 3–5 min) | Alta |
| `0x03` | `EVT_IMPACT_FALL` | Impacto brusco (> 3g) + paso a decúbito lateral | Alta |
| `0x04` | `EVT_IMMOBILITY` | Cese absoluto de micro-movimientos (varianza ≈ 0) | Alta / Crítica si sigue a caída |
| `0x05` | `EVT_SLAUGHTER_SEQ` | Secuencia completa de posible faena (`0x01 -> 0x03 -> 0x04`) | **Crítica (Mesh inmediato)** |
| `0x06` | `EVT_VEHICLE_VIB` | Vibración continua compatible con traslado en camión jaula | **Crítica (Mesh inmediato)** |
| `0x07` | `EVT_TAMPER_CUT` | Apertura del lazo conductor interno del collar | **Crítica (Mesh inmediato)** |

---

## 3. Algoritmo de Red Mesh de Emergencia (*Wake-on-Alert*)

1. **Modo Normal (99.9% del tiempo):** Los nodos duermen y transmiten `EVT_HEARTBEAT` directo al repetidor/gateway cada 30–60 min. No retransmiten tráfico ajeno.
2. **Despertar por CAD (*Channel Activity Detection*):** Cada nodo despierta ~3–5 ms cada $T_{\text{CAD}}$ (ej. 3 s) para detectar portadora LoRa en el canal de emergencia.
3. **Preámbulo Extendido:** Ante una alerta crítica sin ACK del gateway, el nodo transmite un preámbulo de duración $> T_{\text{CAD}}$ (3.5–4 s) que despierta a los nodos vecinos.
4. **Flooding Controlado Anti-Colisiones:**
   - **Deduplicación:** Caché circular en RAM con los últimos 32 pares `(origin_id, msg_seq)`. Si ya fue visto, se descarta.
   - **TTL:** Se decrementa en 1 por salto (`TTL_INIT = 3` o `4`). Si llega a `0`, no se retransmite.
   - **Backoff inverso al RSSI:** Al recibir una alerta válida, el nodo calcula un retardo de espera:
     $$t_{\text{backoff}} = t_{\min} + k \cdot (\text{RSSI}_{\text{recibido}} - \text{RSSI}_{\min}) + \text{jitter}$$
     Los nodos **más lejanos (menor RSSI)** esperan menos y retransmiten primero, maximizando la distancia cubierta por salto. Si un vecino más cercano escucha esa retransmisión con igual `(origin_id, msg_seq)` antes de vencer su timer, cancela su envío.
