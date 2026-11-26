# 🐄 RodeoMesh — Detección Temprana de Cuatrerismo con IoT + Red Mesh LoRa

> **Sistema descentralizado de ultra-bajo costo para detectar faena in-situ y arreo nocturno en grandes extensiones de campo, sin señal celular ni GPS.**

[![Hackathon](https://img.shields.io/badge/Aleph%20Hackathon%20Rosario-Track%20General-green)](https://hacki.crecimiento.build/h/aleph-hackathon-rosario/tracks/general)
[![Hardware](https://img.shields.io/badge/Hardware-LoRa%20433MHz%20%7C%20IMU%203--Ejes-blue)]()
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

---

## 🎥 Demo y Fotos del Prototipo

> **[COMPLETAR EL SÁBADO ANTES DE LAS 17:30]**
> - 🎬 **Video Demo (45–60 seg):** `[Pegar link de YouTube (No listado) / Loom / Drive público]`
> - 🌐 **Dashboard en vivo:** `[Pegar link de Vercel / Netlify / Demo local]`

| Prototipo Físico (Collar Centinela) | Dashboard en Alerta Roja + Red Mesh |
| :---: | :---: |
| ![Collar Prototipo](media/collar_prototipo.jpg) | ![Dashboard Alerta](media/dashboard_alerta.png) |

---

## 🎯 El Problema y a Quién le Sirve

En la ganadería extensiva argentina, el **cuatrerismo** (faena clandestina en el potrero o arreo nocturno hacia camiones jaula) y las muertes no detectadas representan pérdidas críticas:
- Un solo novillo o vaca adulta vale **~\$800 USD**; un camión jaula robado supera los **\$20,000 USD** en una sola noche.
- En la mayoría de los potreros **no hay cobertura 4G**.
- Los collares GPS satelitales comerciales cuestan **\$100–\$200+ USD por unidad** y requieren recarga frecuente, volviéndolos inviables para rodeos extensivos.

**¿A quién le sirve y por qué lo usaría?**
A productores ganaderos medianos y grandes (200 a 5.000+ cabezas), encargados de campo y aseguradoras rurales. Con nuestra estrategia **Plan Centinela** (equipando solo al **20% del rodeo**), un campo de 300 cabezas invierte ~\$2,750 USD y **amortiza el sistema salvando apenas 4 animales**, con infraestructura lista para sumar detección de celo, salud animal y monitoreo de aguadas/tranqueras.

---

## 💡 Nuestra Solución (3 Capas)

```mermaid
flowchart LR
    A["Collar Centinela\n(IMU 3-Ejes + Lazo Tamper)"] -->|"LoRa 433 MHz\nPaquete binario 14 B"| B["Mesh de Emergencia\n(CAD + Backoff por RSSI)"]
    B --> C["Repetidor Solar\n(Molino / Poste alto)"]
    C --> D["Gateway Casco\n(LoRa -> 4G / WiFi)"]
    D --> E["Correlación de Manada\n(Filtro anti-falsas alarmas)"]
    E --> F["Dashboard Web + Alerta\nTelegram / WhatsApp"]
```

1. **Detección en el Borde (Edge sin GPS):**
   - Calcula **ODBA** (*Overall Dynamic Body Acceleration*), picos de impacto, decúbito lateral e **inmovilidad absoluta** (diferenciando rumia/descanso de muerte o collar caído).
   - Incluye un **lazo conductor anti-sabotaje (*Tamper Loop*)** dentro de la correa: si cortan el collar, dispara alerta inmediata.
   - Reconoce patrones críticos: **Faena in-situ** (`Corrida -> Caída -> Inmovilidad absoluta`) y **Arreo nocturno** (desplazamiento sostenido en horario de descanso).
2. **Red Mesh Híbrida de Emergencia (Ultra-Bajo Consumo):**
   - En estado normal (99.9% del tiempo), los collares duermen y solo envían *heartbeats* directos al gateway/repetidor solar.
   - Ante una alarma fuera de cobertura directa, activan **flooding controlado por demanda** (preámbulo largo + *CAD*, deduplicación por `Origin_ID + Msg_Seq`, `TTL` limitado y **backoff inverso al RSSI** para que retransmita primero el nodo más lejano).
3. **Inteligencia de Manada (Cero Falsas Alarmas):**
   - 1 vaca corriendo 15 segundos puede ser un tábano o un perro (se registra como aviso menor).
   - **≥ 3–5 vacas agitadas simultáneamente en horario nocturno** o corte de lazo *Tamper* disparan **Alerta Roja** inmediata al celular del productor.

---

## ⚙️ Prototipo de Hackathon vs. Diseño de Producción

Para la demo en vivo validamos algoritmos, protocolo y alertas con hardware de prototipado rápido; en paralelo documentamos la ingeniería industrializada que resuelve autonomía (2–3 años) y costo unitario:

| Componente | Prototipo Hackathon (Demo En Vivo) | Versión Producción (Escala) | Por qué el cambio |
| :--- | :--- | :--- | :--- |
| **MCU + Radio** | ESP8266 + LoRa Ra-02 (SX1278 433 MHz) | **STM32WL (RAK3172)** o STM32L0 + **SX1262** | Elimina consumo de WiFi y reduce RX a la mitad (~4.6 mA). |
| **Sensor** | MPU6050 (solo acelerómetro) | **LIS3DH / LIS2DW12** (~6 µA a 25 Hz) | Despierta al MCU por interrupción hardware; sin giroscopio innecesario. |
| **Energía** | Batería 18650 / Powerbank USB *(no CR2450)* | **Li-SOCl2 AA (ER14505, 2600 mAh)** + Cap *low-ESR* | Soporta picos de 100 mA en TX y frío rural (-40 °C); 2–3 años de vida. |
| **Costo (COGS)** | ~\$15 USD (prototipo) | **\$17 USD** (500 uds) / **\$10.80 USD** (5.000 uds) | Escalable y rentable para ganadería extensiva. |

📄 Ver detalles técnicos completos:
- [Guía de cableado y pinout del prototipo](hardware/wiring_pinout.md)
- [Lista de materiales (BOM) Prototipo vs. Producción](hardware/bom_prototipo_vs_prod.md)
- [Especificación del paquete binario LoRa (14 bytes) y protocolo Mesh](hardware/packet_spec.md)
- [Modelo de negocio, costos y amortización (ROI)](docs/modelo_negocio_roi.md)

---

## 🛠️ Qué Construimos en Aleph Hackathon Rosario (28/11/2026)

> **Transparencia (Regla Hacki):** La definición del problema, diseño de arquitectura, análisis financiero y documentación base fueron estructurados previamente como propuesta. **Todo el código fuente, firmware, integración hardware y dashboard funcional fueron construidos durante la jornada del sábado 28/11:**
> - [ ] `firmware/collar_node`: Lectura MPU6050, cálculo ODBA, máquina de estados (FSM), detector *Tamper* y transmisión LoRa binaria.
> - [ ] `firmware/gateway_rx`: Receptor LoRa 433 MHz con puente Serial hacia la PC.
> - [ ] `backend/`: Puente Serial/WebSocket, motor de correlación colectiva de manada y bot de alertas Telegram.
> - [ ] `frontend/`: Mapa satelital interactivo, visualización de vaca física + manada simulada, animación de saltos Mesh y calculadora de ROI.

---

## 🚀 Cómo Correr el Proyecto (Quickstart)

> **[ACTUALIZAR EL SÁBADO CON LOS COMANDOS EXACTOS DE TU CÓDIGO]**

### 1. Firmware (Arduino IDE / PlatformIO)
1. Abrir `firmware/collar_node` y flashear en el ESP8266 del collar según [hardware/wiring_pinout.md](hardware/wiring_pinout.md).
2. Abrir `firmware/gateway_rx` y flashear en el ESP8266 receptor conectado por USB.

### 2. Backend + Bot de Alertas
```bash
cd backend
cp .env.example .env   # Configurar puerto Serial y TELEGRAM_BOT_TOKEN
npm install            # o pip install -r requirements.txt
npm start
```

### 3. Frontend (Dashboard Web)
```bash
cd frontend
npm install
npm run dev
```

---

## 👥 Equipo

| Integrante | Rol | Perfil |
| :--- | :--- | :--- |
| **[Nombre 1]** | Hardware / Firmware & LoRa | `[@github]` |
| **[Nombre 2]** | Backend / Protocolo & Bot | `[@github]` |
| **[Nombre 3]** | Frontend / Mapa & Simulador Mesh | `[@github]` |
| **[Nombre 4]** | Negocio / AgTech & Pitch | `[@github]` |
