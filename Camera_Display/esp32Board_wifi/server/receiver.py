"""
摄像头图片接收服务
  POST /upload  → 接收 JPEG, 存 received/
  GET  /latest  → 返回最新一帧 (浏览器看)
  GET  /        → 状态页面
"""
import os, time, threading
from http.server import HTTPServer, BaseHTTPRequestHandler

RECEIVED_DIR = os.path.join(os.path.dirname(__file__), "received")
os.makedirs(RECEIVED_DIR, exist_ok=True)

latest_file = None
count = [0]  # mutable for closure
lock = threading.Lock()

class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        print(f"[{time.strftime('%H:%M:%S')}] {args[0]}")

    def do_GET(self):
        if self.path == "/latest":
            global latest_file
            with lock:
                if latest_file and os.path.exists(latest_file):
                    self.send_response(200)
                    self.send_header("Content-Type", "image/jpeg")
                    self.send_header("Cache-Control", "no-cache")
                    self.end_headers()
                    with open(latest_file, "rb") as f:
                        self.wfile.write(f.read())
                    return
            self.send_error(404, "No image yet")

        elif self.path == "/" or self.path == "/status":
            with lock:
                cnt = count[0]
                fname = os.path.basename(latest_file) if latest_file else "N/A"
            body = f"""<html><head><meta charset=utf-8><title>Receiver</title>
<meta http-equiv=refresh content=2>
<style>body{{font-family:sans-serif;padding:20px;background:#111;color:#eee}}
img{{max-width:90vw;border-radius:8px;margin:10px 0}}</style></head><body>
<h2>📷 摄像头接收服务</h2>
<p>收到帧数: {cnt} | 最新: {fname}</p>
<p><a href=/latest target=_blank>打开最新帧</a></p>
<p><img src=/latest></p>
</body></html>"""
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            self.wfile.write(body.encode())

        else:
            self.send_error(404)

    def do_POST(self):
        global latest_file
        if self.path == "/upload":
            length = int(self.headers.get("Content-Length", 0))
            data = self.rfile.read(length)
            if not data:
                self.send_error(400)
                return

            ts = time.strftime("%Y%m%d_%H%M%S")
            fname = f"frame_{ts}_{count[0]:05d}.jpg"
            fpath = os.path.join(RECEIVED_DIR, fname)
            with open(fpath, "wb") as f:
                f.write(data)

            with lock:
                count[0] += 1
                latest_file = fpath

            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.end_headers()
            self.wfile.write(b"OK")
            print(f"  → saved {fname} ({length} bytes) [total: {count[0]}]")
        else:
            self.send_error(404)

if __name__ == "__main__":
    port = 8080
    print(f"📷 摄像头接收服务 http://0.0.0.0:{port}")
    print(f"   上传端点: POST http://<本机IP>:{port}/upload")
    print(f"   查看画面: http://localhost:{port}/")
    print(f"   存储目录: {RECEIVED_DIR}")
    print()
    HTTPServer(("0.0.0.0", port), Handler).serve_forever()
