# Guion de Pitch (3 Minutos) y Plan del Sábado — Aleph Hackathon Rosario

> **Sede:** UAI (Av. Carlos Pellegrini 1620, Rosario) | **Cierre Hacki:** 18:00 | **Pitches en vivo:** 19:00

---

## 1. Estructura de 5 Slides Limpias

1. **Slide 1 — El Problema (30 s):**
   - Titular: *"\$16,000 dólares perdidos en 30 minutos y sin señal 4G."*
   - Dato visual: 1 vaca = \$800 USD | 1 camión jaula = \$20,000+ USD | GPS satelitales = \$150+ USD y poca batería.
2. **Slide 2 — La Solución (30 s):**
   - Diagrama simple de 3 bloques: **Collar Edge sin GPS** (ODBA + Tamper) $\rightarrow$ **Mesh LoRa por Demanda** $\rightarrow$ **Correlación de Manada + Alerta Telegram/WhatsApp**.
3. **Slide 3 — DEMO EN VIVO (70 s — Protagonista del Pitch):**
   - **Acción 1 (Anti-falsa alarma):** Agitar 1 collar brevemente $\rightarrow$ el mapa muestra evento amarillo sin molestar al productor.
   - **Acción 2 (Sabotaje / Faena en vivo):** Desconectar el cable *Tamper* del collar físico (o simular caída + inmovilidad / arreo nocturno) $\rightarrow$ se dispara la cascada **Mesh animada** en el mapa satelital y **suena la alerta real de Telegram en el celular**.
4. **Slide 4 — De Prototipo a Campo Real (25 s):**
   - Mostrar madurez de ingeniería: *"Hoy demostramos algoritmos y protocolo en ESP8266+MPU6050+LoRa 433; el diseño de producción migra a STM32WL + LIS3DH + Li-SOCl2: 2 a 3 años de autonomía y \$11–\$17 USD de costo."*
5. **Slide 5 — Negocio, Amortización y Expansión (25 s):**
   - **Plan Centinela (20% del rodeo):** Un campo de 300 cabezas invierte \$2,750 USD y **se amortiza salvando solo 4 vacas**.
   - **Escalado sobre el mismo Gateway:** Celo, salud animal, partos, tanques de agua, tranqueras y silobolsas.

---

## 2. Cronograma del Sábado (10:30 – 18:00)

- **10:30 – 12:30:** Firmware MPU6050 + ODBA + Tamper (`A0`) | En paralelo: Dashboard con mapa satelital + 20 vacas.
- **12:30 – 14:30:** Enlace LoRa 433 + puente Serial/WebSocket + Bot Telegram funcionando.
- **14:30 – 16:30:** Armar collar físico prolijo + animación Mesh + calculadora ROI + 5 slides.
- **16:30 – 17:15:** **Code Freeze.** Grabar video demo (45–60 s) y sacar 3 fotos del collar + captura del dashboard.
- **17:15 – 17:30:** Subir todo a GitHub (verificar en **modo incógnito** que el repo sea **PÚBLICO**) y cargar el proyecto en **Hacki** (30 min antes del cierre de las 18:00).
- **17:30 – 19:00:** Ensayar pitch 3 veces cronometrado + verificar HDMI y respaldo USB/hotspot 4G.
