Detección Temprana de Cuatrerismo con IoT + Red Mesh LoRa

> **Sistema descentralizado de ultra-bajo costo para detectar faena in-situ y arreo nocturno en grandes extensiones de campo, sin señal celular ni GPS.**
> TODO utilizar lecturas de movimiento para predecir celo y posibles enfermedades - avisos bot telegram o whatsapp

---`
---

##El Problema y a Quién le Sirve

En la ganadería extensiva argentina, el **cuatrerismo** (faena clandestina en el potrero o arreo nocturno hacia camiones jaula) y las muertes no detectadas representan pérdidas críticas:
- Un solo novillo o vaca adulta vale **~\$800 USD**; un camión jaula robado supera los **\$20,000 USD** en una sola noche.
- En la mayoría de los potreros **no hay cobertura de datos moviles**.
- Los collares GPS satelitales comerciales cuestan **\$100–\$200+ USD por unidad** y requieren recarga frecuente, volviéndolos inviables para rodeos extensivos.

**¿A quién le sirve y por qué lo usaría?**
A productores ganaderos medianos y grandes (200 a 5.000+ cabezas), encargados de campo y aseguradoras rurales. Con estrategia la estrategia económica, un campo de 300 cabezas invierte ~\$2,750 USD y **amortiza el sistema salvando 4 animales**, con infraestructura lista para sumar detección de celo, salud animal y monitoreo.

---

## Solución (3 Capas)

```mermaid
flowchart LR
    A["Collar Centinela\n(IMU 3-Ejes + Lazo Tamper)"] -->|"LoRa 433 MHz\nPaquete binario 14 B"| B["Mesh de Emergencia\n(CAD + Backoff por RSSI)"]
    B --> C["Repetidor Solar\n(Molino / Poste alto)"]
    C --> D["Gateway Casco\n(LoRa -> 4G / WiFi)"]
    D --> E["Correlación de Manada\n(Filtro anti-falsas alarmas)"]
    E --> F["Dashboard Web + Alerta\nTelegram / WhatsApp"]
```

1. **Detección en el Borde (Edge sin GPS):**
   - Calcula **ODBA** (*Overall Dynamic Body Acceleration*), picos de impacto, inclinacion e inmovilidad (diferenciando rumia/descanso de muerte o collar caído).
   - Reconoce patrones críticos: **Faena in-situ** (`Corrida -> Caída -> Inmovilidad absoluta`) y **Arreo nocturno** (desplazamiento sostenido en horario de descanso).
2. **Red Mesh Híbrida de Emergencia (Ultra-Bajo Consumo):**
   - En estado normal (99.9% del tiempo), los collares duermen y solo envían *heartbeats* directos al gateway/repetidor solar.
   - Ante perdida de comunicación de un activo se activa la búsqueda del mismo utilizando red mesh
3. **Inteligencia de Manada (no Falsas Alarmas):**
   - 1 vaca corriendo 15 segundos es un aviso menor - susto normal
   - **≥ 3–5 vacas agitadas simultáneamente en horario nocturno** disparan **Alerta Roja** inmediata.

---
TODO prototipado

| Componente | Prototipo | Versión Producción (Escala) | Por qué el componente |
| :--- | :--- | :--- | :--- |
| **MCU + Radio** | ESP8266 + LoRa Ra-02 (SX1278 433 MHz) | **STM32WL (RAK3172)** o STM32L0 + **SX1262** | Elimina consumo de WiFi y reduce RX a la mitad (~4.6 mA). |
| **Sensor** | MPU6050 (solo acelerómetro) | **LIS3DH / LIS2DW12** (~6 µA a 25 Hz) | Despierta al MCU por interrupción hardware; sin giroscopio innecesario. |
| **Energía** | Batería 18650 / Powerbank USB *(no CR2450)* | **Li-SOCl2 AA (ER14505, 2600 mAh)** + Cap *low-ESR* | Soporta picos de 100 mA en TX y frío rural (-40 °C); 2–3 años de vida. |
| **Costo (COGS)** | ~\$15 USD (prototipo) | **\$17 USD** (500 uds) / **\$10.80 USD** (5.000 uds) | Escalable y rentable para ganadería extensiva. |

