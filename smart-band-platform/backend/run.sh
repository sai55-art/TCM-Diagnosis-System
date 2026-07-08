#!/bin/bash
cd ~/smart-band-platform/backend
fuser -k 8000/tcp 2>/dev/null
sleep 1
nohup venv/bin/python -m uvicorn app.main:app --host 0.0.0.0 --port 8000 > ~/smart-band.log 2>&1 &
echo "Backend started"
