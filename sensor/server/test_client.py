"""
ESP32 Health Monitor Test Client

Polls ESP32 HTTP server's /api/latest endpoint and displays sensor data.

Usage:
  python test_client.py                  # default: 192.168.1.42
  python test_client.py 192.168.1.100    # specify ESP32 IP
"""

import sys, os, json, time, urllib.request

# Force UTF-8 on Windows
if sys.platform == "win32":
    import io
    sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8")

ESP32_IP = sys.argv[1] if len(sys.argv) > 1 else "192.168.1.42"
URL = f"http://{ESP32_IP}/api/latest"

GREEN  = "\033[92m"
YELLOW = "\033[93m"
BLUE   = "\033[94m"
RED    = "\033[91m"
RESET  = "\033[0m"
BOLD   = "\033[1m"

def fetch():
    try:
        with urllib.request.urlopen(URL, timeout=3) as resp:
            return json.loads(resp.read())
    except urllib.error.URLError as e:
        return {"error": str(e.reason)}
    except Exception as e:
        return {"error": str(e)}

def color_bpm(val):
    if val < 50:   return RED
    if val > 120:  return YELLOW
    return GREEN

def color_spo2(val):
    if val < 90:   return RED
    if val < 95:   return YELLOW
    return GREEN

def color_gas(val):
    if val > 1.0:  return RED
    if val > 0.5:  return YELLOW
    return RESET

print(f"{BOLD}ESP32 Health Monitor Test Client{RESET}")
print(f"Target: {BLUE}{URL}{RESET}")
print(f"Press Ctrl+C to stop\n")

beat_count = 0
errors = 0

try:
    while True:
        data = fetch()

        if "error" in data:
            errors += 1
            print(f"{RED}[ERR]{RESET} {data['error']} {'..' * errors}")
            time.sleep(2)
            continue

        errors = 0
        bpm    = data.get("bpm_avg", 0)
        bpm_i  = data.get("bpm_inst", 0)
        spo2   = data.get("spo2", 0)
        finger = data.get("finger", False)
        beats  = data.get("beats", 0)
        h2s    = data.get("h2s", 0)
        nh3    = data.get("nh3", 0)
        voc    = data.get("voc", 0)
        temp   = data.get("temp", 0)
        press  = data.get("pressure", 0) / 100.0  # Pa → hPa
        alt     = data.get("altitude", 0)
        btemp   = data.get("body_temp", 0)

        # Heart rate
        hr_str = f"{color_bpm(bpm)}{BOLD}{bpm:5.1f}{RESET} BPM"
        if finger:
            hr_str += f"  {GREEN}[ON]{RESET}  INST:{bpm_i:.1f}  Beats:{beats}"
        else:
            hr_str += f"  {RED}[OFF]{RESET}"

        # SpO2
        spo2_str = f"{color_spo2(spo2)}{BOLD}{spo2:5.1f}{RESET} %%"

        # Gas
        gas_parts = []
        for name, val in [("H2S", h2s), ("NH3", nh3), ("VOC", voc)]:
            c = color_gas(val)
            gas_parts.append(f"{c}{name}={val:.1f}{RESET}")
        gas_str = " | ".join(gas_parts)

        print(f"[{time.strftime('%H:%M:%S')}]  "
              f"HR {hr_str}  |  SpO2: {spo2_str}  |  GAS {gas_str}")
        print(f"        BMP180:  T={temp:.1f}C  P={press:.1f}hPa  Alt={alt:.1f}m  |  Body: {btemp:.2f}C")

        time.sleep(2)

except KeyboardInterrupt:
    print(f"\n{BOLD}Stopped.{RESET}")
