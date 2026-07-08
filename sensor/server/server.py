"""
ESP32-S3 Health Monitor — Data Receiver Service

Receives heart rate + SpO2 + gas sensor data from ESP32 via HTTP POST.
Provides a live dashboard at http://<host>:8000

Usage:
  pip install fastapi uvicorn
  python server.py
"""

import json
import time
from datetime import datetime
from fastapi import FastAPI, Request
from fastapi.responses import HTMLResponse
import uvicorn

app = FastAPI(title="Health Monitor Receiver")

# In-memory store: latest readings + history
latest = {
    "bpm_inst": 0.0, "bpm_avg": 0.0, "spo2": 0.0,
    "finger": False, "beats": 0,
    "body_temp": 0.0,
    "last_update": "",
}

history = []  # list of {time, bpm_avg, spo2, h2s, nh3, voc}
MAX_HISTORY = 120  # 2 minutes at 1/sec


@app.post("/api/data")
async def receive_data(req: Request):
    global latest
    body = await req.json()
    ts = datetime.now().strftime("%H:%M:%S")

    latest["bpm_inst"] = body.get("bpm_inst", 0)
    latest["bpm_avg"]  = body.get("bpm_avg", 0)
    latest["spo2"]     = body.get("spo2", 0)
    latest["finger"]   = body.get("finger", False)
    latest["beats"]    = body.get("beats", 0)
    latest["body_temp"] = body.get("body_temp", 0.0)
    latest["last_update"] = ts

    # Append to history
    history.append({
        "time": ts, "bpm": latest["bpm_avg"], "spo2": latest["spo2"],
        "body_temp": latest["body_temp"],
    })
    if len(history) > MAX_HISTORY:
        history.pop(0)

    return {"status": "ok"}


@app.get("/", response_class=HTMLResponse)
async def dashboard():
    return DASHBOARD_HTML


@app.get("/api/latest")
async def get_latest():
    return latest


@app.get("/api/history")
async def get_history():
    return history[-60:]  # last 60 points


DASHBOARD_HTML = """<!DOCTYPE html>
<html lang="zh">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Health Monitor Dashboard</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
body{font-family:'Segoe UI',sans-serif;background:#0f1923;color:#e0e0e0;min-height:100vh}
.header{background:#1a2733;padding:16px 24px;border-bottom:2px solid #2d4a5e}
.header h1{font-size:20px;color:#4fc3f7}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:16px;padding:20px}
.card{background:#1a2733;border-radius:12px;padding:20px;border:1px solid #2d4a5e}
.card h3{font-size:13px;color:#78909c;text-transform:uppercase;margin-bottom:12px}
.big{font-size:48px;font-weight:700;font-family:monospace}
.unit{font-size:18px;color:#78909c;margin-left:4px}
.hr .big{color:#4fc3f7}
.spo2 .big{color:#81c784}
.body-temp .big{color:#e040fb}
.chart-row{grid-column:1/-1}
.chart-row .card{padding:16px}
canvas{width:100%;height:300px}
.status{display:inline-block;width:10px;height:10px;border-radius:50%;margin-right:6px}
.on{background:#66bb6a;box-shadow:0 0 6px #66bb6a}
.off{background:#ef5350}
.footer{text-align:center;padding:12px;color:#546e7a;font-size:12px}
</style>
</head>
<body>
<div class="header">
  <h1>ESP32-S3 Health Monitor</h1>
  <span style="color:#78909c;font-size:12px" id="last-update">--</span>
</div>
<div class="grid">
  <div class="card hr">
    <h3><span class="status" id="finger-led"></span> Heart Rate</h3>
    <span class="big" id="bpm">--</span><span class="unit">BPM</span>
    <div style="color:#78909c;font-size:12px;margin-top:4px">INST: <span id="bpm-inst">--</span> | Beats: <span id="beats">0</span></div>
  </div>
  <div class="card spo2">
    <h3>Blood Oxygen</h3>
    <span class="big" id="spo2">--</span><span class="unit">%</span>
  </div>
  <div class="card body-temp">
    <h3>Body Temp (AS6221)</h3>
    <span class="big" id="body-temp">--</span><span class="unit">°C</span>
    <div style="color:#78909c;font-size:11px;margin-top:4px">±0.09°C precision</div>
  </div>
  <div class="chart-row card">
    <canvas id="chart"></canvas>
  </div>
</div>
<div class="footer" id="footer">Waiting for data...</div>

<script>
const colors = {bpm:'#4fc3f7',spo2:'#81c784',h2s:'#ffb74d',nh3:'#ffa726',voc:'#ff9800'};
const history = [];
const MAX = 120;

async function refresh() {
  try {
    let r = await fetch('/api/latest');
    let d = await r.json();
    document.getElementById('bpm').textContent = d.bpm_avg.toFixed(1);
    document.getElementById('bpm-inst').textContent = d.bpm_inst.toFixed(1);
    document.getElementById('spo2').textContent = d.spo2.toFixed(1);
    document.getElementById('beats').textContent = d.beats;
    document.getElementById('body-temp').textContent = (d.body_temp || 0).toFixed(2);
    document.getElementById('last-update').textContent = 'Last: ' + d.last_update;
    let led = document.getElementById('finger-led');
    led.className = 'status ' + (d.finger ? 'on' : 'off');

    history.push({time:d.last_update,bpm:d.bpm_avg,spo2:d.spo2,body_temp:d.body_temp});
    if(history.length > MAX) history.shift();
    drawChart();

    document.getElementById('footer').textContent = 'Live | ' + d.last_update;
  } catch(e) {
    document.getElementById('footer').textContent = 'No data - waiting for ESP32...';
  }
}

function drawChart() {
  let canvas = document.getElementById('chart');
  let ctx = canvas.getContext('2d');
  let W = canvas.width = canvas.offsetWidth;
  let H = canvas.height = canvas.offsetHeight;
  ctx.clearRect(0,0,W,H);
  if(history.length < 2) return;

  // Background
  ctx.fillStyle = '#1a2733'; ctx.fillRect(0,0,W,H);
  // Grid
  ctx.strokeStyle = '#253545'; ctx.lineWidth = 1;
  for(let i=0;i<5;i++){let y=20+i*(H-40)/4;ctx.beginPath();ctx.moveTo(0,y);ctx.lineTo(W,y);ctx.stroke()}

  // Plot BPM (left axis, 0-150)
  let plot = (vals, min, max, color) => {
    ctx.strokeStyle = color; ctx.lineWidth = 2; ctx.beginPath();
    for(let i=0;i<vals.length;i++){
      let x = i/(vals.length-1)*W;
      let y = H-20-(vals[i]-min)/(max-min)*(H-40);
      if(i===0) ctx.moveTo(x,y); else ctx.lineTo(x,y);
    }
    ctx.stroke();
  };

  let bpms = history.map(h=>h.bpm);
  let spo2s = history.map(h=>h.spo2);
  if(bpms.some(v=>v>0)) plot(bpms,30,150,colors.bpm);
  // Plot SpO2 (right axis, 80-100)
  let plot2 = (vals, min, max, color) => {
    ctx.strokeStyle = color; ctx.lineWidth = 2; ctx.setLineDash([4,4]); ctx.beginPath();
    for(let i=0;i<vals.length;i++){
      let x = i/(vals.length-1)*W;
      let y = H-20-(vals[i]-min)/(max-min)*(H-40);
      if(i===0) ctx.moveTo(x,y); else ctx.lineTo(x,y);
    }
    ctx.stroke(); ctx.setLineDash([]);
  };
  if(spo2s.some(v=>v>0)) plot2(spo2s,80,100,colors.spo2);

  // Labels
  ctx.fillStyle = '#4fc3f7'; ctx.font='11px monospace'; ctx.fillText('BPM (0-150)', 4, 14);
  ctx.fillStyle = '#81c784'; ctx.fillText('SpO2 (80-100)', 4, 28);
}

refresh();
setInterval(refresh, 2000);
</script>
</body>
</html>"""

if __name__ == "__main__":
    uvicorn.run(app, host="0.0.0.0", port=8000)
