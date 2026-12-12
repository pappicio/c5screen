#!/bin/sh
# Starts the fake printer, checks Klipper and Moonraker answer, stops it.
set -e
cd "$(dirname "$0")/.."
python3 -I tests/fake_printer.py --uds /tmp/c5screen-fake-uds --port 7126 > /tmp/c5screen-fake.log 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null' EXIT
sleep 1
printf '{"id":1,"method":"info"}\003' | nc -U -w 1 /tmp/c5screen-fake-uds | tr '\003' '\n' | grep -q '"state": "ready"'
curl -fsS -o /dev/null http://127.0.0.1:7126/server/files/gcodes/.thumbs/x.png
echo ok
