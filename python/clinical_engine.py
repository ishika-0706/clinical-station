import time
import serial
import serial.tools.list_ports
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from scipy.signal import butter, sosfiltfilt, find_peaks
from collections import deque

# ---------------- 1. AUTO-DETECT ARDUINO PORT ----------------
def find_arduino_port():
    ports = list(serial.tools.list_ports.comports())
    for p in ports:
        if "Arduino" in p.description or "UNO" in p.description or "USB" in p.description or "ACM" in p.device:
            return p.device
    return ports[0].device if ports else None

PORT = find_arduino_port()
BAUD = 115200
print(f"Connecting to Arduino UNO R4 on {PORT} at {BAUD} baud...")

ser = serial.Serial(PORT, BAUD, timeout=0.1)
time.sleep(2.0)  # Wait for UNO R4 auto-reset

# ---------------- 2. SIGNAL PROCESSING SETUP ----------------
FS = 20.0  # 20 Hz sampling rate (50 ms interval)
ppg_buffer = deque(maxlen=200)  # 10-second rolling window
bpm_history = deque(maxlen=5)
log_records = []

def bandpass_filter(signal_array, lowcut=0.7, highcut=3.5, fs=FS, order=2):
    """Isolates cardiac pulse frequencies (42–210 BPM) from DC drift & high-freq noise."""
    if len(signal_array) < 30:
        return np.array(signal_array)
    nyq = 0.5 * fs
    sos = butter(order, [lowcut / nyq, highcut / nyq], btype="band", output="sos")
    return sosfiltfilt(sos, signal_array)

def compute_live_bpm(filtered_ppg, fallback_hr):
    """Detects systolic peaks in the filtered optical PPG signal to estimate live BPM."""
    if len(filtered_ppg) < 60:
        return fallback_hr
    peaks, _ = find_peaks(filtered_ppg, distance=int(FS * 0.4), prominence=np.std(filtered_ppg) * 0.5)
    if len(peaks) >= 2:
        rr_intervals = np.diff(peaks) / FS
        bpm = 60.0 / np.mean(rr_intervals)
        if 45.0 <= bpm <= 180.0:
            bpm_history.append(bpm)
            return round(float(np.median(bpm_history)), 1)
    return fallback_hr

# ---------------- 3. HYBRID CLINICAL SCENARIO GENERATOR ----------------
def get_simulated_vitals(elapsed_sec):
    """
    Generates a 60-second clinical progression:
      0–20s : Stable Baseline
     20–40s : Progressive Febrile Response (Pyrexia)
     40–60s : Acute Hypoxic Desaturation + Tachycardia
    """
    t = elapsed_sec % 60.0
    noise_hr = np.random.normal(0, 1.2)
    noise_o2 = np.random.normal(0, 0.2)
    noise_tp = np.random.normal(0, 0.05)

    if t < 20:
        return 75.0 + noise_hr, 98.2 + noise_o2, 36.8 + noise_tp, "Baseline"
    elif t < 40:
        prog = (t - 20.0) / 20.0
        return 78.0 + 28.0 * prog + noise_hr, 97.5 - 1.5 * prog + noise_o2, 37.0 + 1.8 * prog + noise_tp, "Pyrexia"
    else:
        prog = (t - 40.0) / 20.0
        return 106.0 + 26.0 * prog + noise_hr, 95.0 - 6.5 * prog + noise_o2, 38.8 + 0.4 * prog + noise_tp, "Hypoxia_Alert"

# ---------------- 4. REAL-TIME TELEMETRY LOOP & LIVE PLOT ----------------
plt.ion()
fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(10, 6))
start_time = time.time()
last_tx_time = 0

print("Streaming live telemetry! Place fingertip gently over Red LED + LDR. Press Ctrl+C to stop and save CSV.\n")

try:
    while True:
        now = time.time()
        elapsed = now - start_time

        # Read incoming telemetry line from UNO R4
        if ser.in_waiting > 0:
            line = ser.readline().decode("utf-8", errors="ignore").strip()
            parts = line.split(",")
            if len(parts) == 5:
                try:
                    raw_ppg = float(parts[0])
                    room_temp = float(parts[1])
                    room_hum = float(parts[2])
                    news2 = int(parts[3])
                    muted = int(parts[4])

                    ppg_buffer.append(raw_ppg)
                    filt_ppg = bandpass_filter(np.array(ppg_buffer))

                    sim_hr, sim_o2, sim_temp, phase = get_simulated_vitals(elapsed)
                    # Use live optical fingertip BPM if finger signal variance is strong; else fallback to scenario HR
                    finger_detected = np.std(ppg_buffer) > 8.0 and len(ppg_buffer) >= 60
                    active_hr = compute_live_bpm(filt_ppg, sim_hr) if finger_detected else round(sim_hr, 1)

                    # Transmit updated vitals packet to UNO R4 at 2 Hz
                    if now - last_tx_time >= 0.5:
                        last_tx_time = now
                        packet = f"<HR:{active_hr:.1f},SPO2:{sim_o2:.1f},TEMP:{sim_temp:.1f}>\n"
                        ser.write(packet.encode("utf-8"))

                        log_records.append({
                            "Timestamp_s": round(elapsed, 2),
                            "Phase": phase,
                            "HR_BPM": active_hr,
                            "HR_Source": "Optical_PPG" if finger_detected else "HIL_Sim",
                            "SpO2_Pct": round(sim_o2, 1),
                            "BodyTemp_C": round(sim_temp, 1),
                            "WardTemp_C": room_temp,
                            "WardHum_Pct": room_hum,
                            "NEWS2_Score": news2,
                            "Alarm_Muted": muted
                        })

                        # Update Live Plot
                        ax1.clear()
                        ax1.plot(filt_ppg, color="#d62728", linewidth=1.5)
                        ax1.set_title(f"Filtered Fingertip Optical PPG Waveform | Source: {'LIVE FINGER' if finger_detected else 'HIL SIM'} | HR: {active_hr} BPM")
                        ax1.set_ylabel("Amplitude (a.u.)")

                        ax2.clear()
                        df_live = pd.DataFrame(log_records[-80:])
                        ax2.plot(df_live["Timestamp_s"], df_live["SpO2_Pct"], label="SpO2 (%)", color="#1f77b4")
                        ax2.plot(df_live["Timestamp_s"], df_live["BodyTemp_C"], label="Body Temp (°C)", color="#ff7f0e")
                        ax2.plot(df_live["Timestamp_s"], df_live["NEWS2_Score"] * 10, label="NEWS2 Score (x10)", linestyle="--", color="#2ca02c")
                        ax2.set_title(f"Multi-Parameter Clinical Telemetry | Ward: {room_temp}°C, {room_hum}% RH | NEWS2: {news2}")
                        ax2.set_xlabel("Session Time (s)")
                        ax2.legend(loc="upper left")
                        plt.tight_layout()
                        plt.pause(0.01)

                except ValueError:
                    pass

except KeyboardInterrupt:
    print("\nSession ended by user.")
finally:
    ser.close()
    if log_records:
        df_out = pd.DataFrame(log_records)
        df_out.to_csv("session_log.csv", index=False)
        print(f"Saved {len(df_out)} clinical telemetry records to 'triage_session_log.csv'.")