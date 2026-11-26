# Firmware RodeoMesh (Collar + Antena Repetidora + Antena Gateway)

Incluye los **3 firmwares completos** listos para compilar tanto en **Arduino IDE** como en **PlatformIO**, compartiendo el protocolo binario de 14 bytes ([common/rodeomesh_protocol.h](common/rodeomesh_protocol.h)).

---

## 1. Arquitectura de los 3 Nodos

| Carpeta | Rol en el campo | Funciones implementadas |
| :--- | :--- | :--- |
| [`collar_node/`](collar_node/collar_node.ino) | **Collar Bovino Centinela** | Driver directo MPU6050 (giroscopio apagado, ±8g, DLPF 21 Hz), autocalibración de postura al encender, cálculo de **ODBA**, impactos, inclinación, vibración vehicular, inmovilidad absoluta, **lazo Tamper en `A0`**, transmisión LoRa binaria, relay Mesh de emergencia con backoff inverso al RSSI y **Plan B por Serial USB**. |
| [`repeater_node/`](repeater_node/repeater_node.ino) | **Antena Repetidora Solar** | Escucha continua en 433 MHz, verificación de firma MIC, cola no bloqueante de 4 slots con **backoff prioritario** (más rápido que los collares), supresión de duplicados, propagación de `ACK_STOP` y latido propio de salud/batería (`PKT_REPEATER_HB`). |
| [`gateway_rx/`](gateway_rx/gateway_rx.ino) | **Antena Base / Gateway Casco** | Recepción LoRa 433 MHz, verificación de longitud y firma MIC, deduplicación, emisión inmediata de `ACK_STOP` ante alarmas, salida **NDJSON por Serial (`115200`)** lista para el backend y comando `PING`/`STATUS`. |

---

## 2. Cómo Compilar y Flashear

### Opción A: Arduino IDE (rápido)
1. Instalar soporte de placas **ESP8266** (`esp8266 by ESP8266 Community`).
2. En **Administrador de Bibliotecas**, instalar **`LoRa` by Sandeep Mistry** (v0.8.0). *(No se requieren librerías externas para el MPU6050).*
3. Abrir cualquiera de los `.ino` (`collar_node.ino`, `repeater_node.ino` o `gateway_rx.ino`). Cada carpeta ya incluye su copia de `rodeomesh_protocol.h` para compilar sin configuraciones extra.
4. Seleccionar placa **NodeMCU 1.0 (ESP-12E Module)** o **LOLIN (Wemos) D1 mini**, elegir puerto COM y subir.

### Opción B: PlatformIO (VS Code)
```bash
cd firmware
pio run -e collar_node -t upload     # Subir al collar
pio run -e repeater_node -t upload   # Subir a la antena repetidora
pio run -e gateway_rx -t upload      # Subir al gateway receptor
```

---

## 3. Notas Importantes Antes de Probar en Vivo

* **Antena siempre conectada:** Nunca enciendas un módulo LoRa 433 transmitiendo sin su antena ($\lambda/4 \approx 17\text{ cm}$), ya que puede dañar el amplificador RF.
* **Cableado seguro ESP8266:** Seguir exactamente [`../hardware/wiring_pinout.md`](../hardware/wiring_pinout.md) (`DIO0` desconectado en modo polling, lazo *Tamper* en `A0` con resistencia de 10 kΩ a `3V3`).
* **Modo Demo vs. Campo Real:** En `collar_node.ino`, la constante `#define HACKATHON_DEMO_MODE 1` acorta las ventanas a pocos segundos para probar en vivo frente al jurado; cambiar a `0` para tiempos de campo real (30 min heartbeat, 3 min arreo, 20 min inmovilidad).
* **Calibración de postura:** Al encender el collar, mantenerlo **quieto y derecho ~1 segundo** para que registre el vector gravedad base antes de empezar a moverlo.
* **Nota de transparencia para Hacki:** Si suben este firmware como base o lo modifican durante el sábado 28/11, indíquenlo claramente en el `README.md` raíz cumpliendo la regla del Track General.
