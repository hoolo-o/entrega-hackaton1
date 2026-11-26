# Guía de Cableado y Pinout — Prototipo Hackathon (ESP8266)

Esta guía está verificada para placas **NodeMCU (ESP-12E)** o **Wemos D1 Mini**, evitando conflictos con los pines de arranque (*boot straps* `GPIO0`, `GPIO2`, `GPIO15`).

> ⚠️ **ADVERTENCIA CRÍTICA DE ENERGÍA:**
> **NO alimentar con pila de botón CR2450.** Su resistencia interna (10–20 Ω) provoca caída de voltaje inmediata (*brownout*) ante los picos de 80–120 mA del ESP8266 y LoRa TX.
> Para el prototipo de hackathon usar **Powerbank 5V por USB** o **celda 18650 (con regulador 3.3V / shield)**. En producción se migra a **Li-SOCl2 AA (ER14505) + capacitor low-ESR**.

---

## 1. Nodo Collar (Emisor: ESP8266 + MPU6050 + LoRa 433 + Lazo Tamper)

### A. Acelerómetro MPU6050 (Bus I2C)
| Pin MPU6050 | Pin NodeMCU / D1 Mini | GPIO ESP8266 | Notas |
| :--- | :---: | :---: | :--- |
| `VCC` | `3V3` | — | Alimentar siempre a **3.3V** |
| `GND` | `GND` | — | Tierra común |
| `SCL` | `D1` | `GPIO5` | Reloj I2C estándar |
| `SDA` | `D2` | `GPIO4` | Datos I2C estándar |
| `AD0` | `GND` (o libre) | — | Dirección I2C `0x68` |

### B. Módulo LoRa 433 MHz (Ra-02 / SX1278 — Bus SPI)
| Pin LoRa (Ra-02) | Pin NodeMCU / D1 Mini | GPIO ESP8266 | Notas |
| :--- | :---: | :---: | :--- |
| `VCC` / `3.3V` | `3V3` | — | **NUNCA conectar a 5V** (quema el SX1278). Soldar capacitor de 100–470 µF entre `3V3` y `GND` cerca del módulo. |
| `GND` | `GND` | — | Tierra común |
| `SCK` | `D5` | `GPIO14` | Hardware SPI Clock |
| `MISO` | `D6` | `GPIO12` | Hardware SPI MISO |
| `MOSI` | `D7` | `GPIO13` | Hardware SPI MOSI |
| `NSS` (`CS`) | `D8` | `GPIO15` | Chip Select SPI (pull-down integrado en NodeMCU) |
| `RST` | `D0` | `GPIO16` | Reset por software |
| `DIO0` | *(No conectar en modo polling)* | — | ⚠️ No conectar a `D3`/`D4` porque `DIO0` en LOW puede bloquear el boot del ESP8266. Usar `LoRa.parsePacket()` en el loop. |

> 📡 **Antena 433 MHz:** Nunca transmitas sin antena conectada (puede dañar la etapa RF). Si usas un alambre rígido de cobre de **16.5–17.3 cm** ($\lambda/4$) soldado al pin `ANT`, obtendrás mucho mejor alcance que con la espiral corta.

### C. Lazo Anti-Sabotaje (*Tamper Loop*) — Sin conflictos de boot
Se conecta en el pin analógico **`A0`** para no interferir con ningún pin digital de arranque:

```text
  3V3 ──[ Resistencia 10 kΩ ]──┬──► Pin A0 (NodeMCU / Wemos D1 Mini)
                               │
                     [ Lazo cable collar ]   (conector / cable pelado para demo)
                               │
                              GND
```

- **Collar intacto (lazo cerrado):** `A0` conectado a `GND` $\rightarrow$ lectura ADC `≈ 0–30` (**OK**).
- **Collar cortado/abierto:** `A0` sube a ~3.2V por la resistencia de 10 kΩ $\rightarrow$ lectura ADC `> 700` (**ALERTA TAMPER INMEDIATA**).
- *(Válido para NodeMCU / Wemos D1 Mini que traen divisor resistivo interno en `A0` hasta 3.3V).*

---

## 2. Nodo Gateway Receptor (ESP8266 + LoRa 433 -> PC por USB)

Usa exactamente la **misma tabla SPI de LoRa** (`D5`, `D6`, `D7`, `D8`, `D0`, `3V3`, `GND`). No necesita MPU6050 ni lazo Tamper.
- Se conecta por cable USB a la notebook del equipo.
- Cada paquete LoRa recibido se imprime por Serial a `115200 baudios` en formato JSON de una línea para que el backend lo lea y envíe al Dashboard y al Bot de Telegram.

---

## 3. Plan B de Contingencia para el Escenario (Pitch en Vivo)

Si el salón del pitch presenta demasiada interferencia RF en 433 MHz:
- Conectar el **Collar Físico directamente por cable USB** a la notebook y activar `#define DIRECT_SERIAL_FALLBACK true` en el firmware.
- El collar seguirá leyendo el MPU6050 real y el lazo *Tamper* real, enviando las mismas tramas al backend con 100% de confiabilidad durante los 3 minutos del pitch.
