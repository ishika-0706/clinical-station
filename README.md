# Clinical Triage & Telemetry Station

A closed-loop bedside clinical decision support prototype built on an **Arduino UNO R4** and **Python**, combining real-time optical photoplethysmography (PPG) heart-rate acquisition, environmental ward monitoring, and hybrid physiological telemetry to evaluate **National Early Warning Score 2 (NEWS2)** clinical escalation protocols.

---

## System Architecture

```text
+-----------------------------------------------------------------------+
|                     ARDUINO UNO R4 (C++ Firmware)                     |
|                                                                       |
|  [Optical PPG Sensor: Red LED + LDR] ---> Analog A0 (20 Hz Raw Wave)  |
|  [DHT11 Ward Sensor] -------------------> Digital D2 (Temp & RH %)    |
|  [Push Buttons] ------------------------> D3 (Mute) | D4 (Sim Cycle)  |
|                                                                       |
|  [NEWS2 Triage Engine] ---> I2C 1602 LCD | RGB LED | Active Buzzer    |
+-----------------------------------+-----------------------------------+
                                    |
                         USB Serial (115200 baud)
                        Bi-Directional Telemetry
                                    |
+-----------------------------------v-----------------------------------+
|               PYTHON HIL TELEMETRY & SIGNAL ENGINE                    |
|                                                                       |
|  1. SciPy 2nd-Order Butterworth Bandpass Filter (0.7 - 3.5 Hz)        |
|  2. Systolic Peak Detection + 5-Window Rolling Median BPM Stabilizer  |
|  3. Hybrid SpO2 / Pyrexia / Hypoxia Scenario Streamer (<HR,SPO2,TEMP>) |
|  4. Live 2-Panel Matplotlib Dashboard & CSV Session Logger            |
+-----------------------------------------------------------------------+
```
## Key Features

* Real-Time Optical Pulse Acquisition (PPG): Uses a 625 nm Red LED (D6) paired with a photoresistor voltage divider (A0) to capture live fingertip arterial blood-volume changes at 20 Hz.

* Biomedical Signal Processing (SciPy): Filters raw optical signals through a zero-phase 2nd-order Butterworth bandpass filter (0.7–3.5 Hz, corresponding to 42–210 BPM) to suppress DC baseline drift and 50 Hz ambient light flicker, followed by systolic peak detection and rolling-median outlier rejection.

* Automated NEWS2 Bedside Escalation: Evaluates physiological parameters in real time on the microcontroller and drives graduated visual and acoustic alerts:

    1. Score 0 (NORMAL): Solid Green status LED.
    2. Score 1–4 (MONITOR): Solid Amber warning LED.
    3. Score 5–6 or Single Parameter = 3 (ALERT:URG): 1 Hz flashing Red LED + intermittent acoustic alarm.
    4. Score >= 7 (CRIT:EMERG): 4 Hz rapid flashing Red LED + continuous alarm with hardware nurse-acknowledge mute (D3).

* Standalone & HIL Operating Modes: Operates seamlessly either tethered to the Python HIL simulator/dashboard over 115200 baud serial or standalone via onboard scenario cycling (D4).

* Automated Session Telemetry Logging: Exports timestamped physiological vitals, heart-rate acquisition source (Optical_PPG vs. HIL_Sim), ambient ward climate metrics, and NEWS2 scores to triage_session_log.csv upon session exit.
