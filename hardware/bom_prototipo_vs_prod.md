# Lista de Materiales (BOM): Prototipo vs. Producción

## 1. Hallazgos Críticos de Ingeniería (Lecciones de Diseño)

Al diseñar el producto evaluamos la lista inicial habitual de prototipado (`ESP8266 + MPU6050 + LoRa 433 + CR2450`) y detectamos 4 limitaciones físicas que impedían llevarlo directamente al campo:

1. **Pila CR2450 inviable:** Su resistencia interna (10–20 Ω) provoca *brownout* instantáneo ante picos de 80–120 mA en TX de LoRa/ESP8266. **Solución:** Batería industrial **Li-SOCl2 AA (ER14505, 3.6V, 2600 mAh)** + capacitor *low-ESR* (soporta hasta -40 °C y ofrece 2–3 años de autonomía).
2. **ESP8266 ineficiente a batería:** Consume ~70 mA al despertar, no tiene wake-up por interrupción externa sin reset y paga silicio WiFi innecesario en el potrero. **Solución:** SoC integrado **STM32WL (RAK3172)** o **STM32L0 + SX1262**.
3. **MPU6050 excesivo en consumo:** Consume ~3.9 mA con giroscopio (innecesario para actividad ganadera). **Solución:** Acelerómetro MEMS **LIS3DH / LIS2DW12** (~6 µA a 25 Hz) con interrupción hardware y FIFO interno.
4. **Mesh continuo mata baterías:** Escuchar continuamente en RX (~11 mA en SX1278) agota una AA en ~9 días. **Solución:** Arquitectura híbrida (**Estrella hacia repetidores solares + Mesh de Emergencia *Wake-on-Alert* con CAD**).

---

## 2. Comparativa de Costos Unitarios (COGS puesto en mano)

### A. Collar Bovino (Nodo Animal)

| Rubro | Piloto (50 uds) | Lote Inicial (500 uds) | Escala (5.000 uds) |
| :--- | :---: | :---: | :---: |
| MCU + Radio LoRa (STM32WL / RAK3172 o SX1262+MCU) | \$6.50 | \$4.80 | \$3.50 |
| Acelerómetro ultra-bajo consumo (LIS3DH / LIS2DW12) | \$1.20 | \$0.75 | \$0.45 |
| Batería Li-SOCl2 AA (ER14505) + Cap *low-ESR* / HLC | \$4.20 | \$2.80 | \$2.00 |
| PCB 2 capas + pasivos + antena $\lambda/4$ + montaje SMT | \$4.50 | \$2.20 | \$1.10 |
| Carcasa IP67 + Resina epoxi (*potting*) + Correa + Hebilla + Lazo *Tamper* | \$7.50 | \$4.00 | \$2.20 |
| Envíos, nacionalización (~25%) + QA/merma (5%) | \$4.10 | \$2.45 | \$1.55 |
| **COSTO TOTAL UNITARIO (COGS)** | **\$28.00** | **\$17.00** | **\$10.80** |

### B. Infraestructura por Campo (COGS)

| Equipo | Componentes clave | COGS Estimado |
| :--- | :--- | :---: |
| **Gateway Base (Casco)** | Concentrador LoRa + Módulo 4G/SMS + Antena externa 6–8 dBi + Respaldo 12V | **\$150 USD** |
| **Repetidor Solar (Molino/Poste)** | MCU + LoRa + Panel 10W + Batería LiFePO4 + Antena 5–6 dBi + Caja IP65 | **\$75 USD** |
| **Kit Base Típico** | 1 Gateway + 1 Repetidor (cubre 1.000–3.000 ha en llanura) | **\$225 USD** |

### C. Costo Operativo Recurrente (OPEX Técnico)
- **SIM IoT/M2M + SMS respaldo:** \$2–\$4 USD/mes por campo.
- **Servidor Cloud + Bot alertas:** \$0.05–\$0.15 USD/mes por collar.
- **Total OPEX por campo (300 cabezas):** **< \$10 USD/mes**.
