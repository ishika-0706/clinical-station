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
