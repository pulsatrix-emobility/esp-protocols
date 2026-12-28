#!/bin/bash
# Build with AddressSanitizer and run the four scenarios. Needs IDF_PATH (ESP-IDF 5.2) on Linux; see README.md.
set -e
cd "$(dirname "$0")"
[ -f cert.pem ] || openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 2 -subj /CN=localhost 2>/dev/null
idf.py -B build build > build.log 2>&1 || { tail -20 build.log; exit 1; }
python3 resetserver.py & python3 resetserver.py silent & python3 pingserver.py > ping.log & sleep 1
trap 'kill %1 %2 %3 2>/dev/null' EXIT
export ASAN_OPTIONS=detect_leaks=0:handle_abort=1
echo "== silent: a failed send must lead to a disconnect within 5 s";  SILENT=1 build/host_race.elf
echo "== reset: sends while the server resets the connection";       ROUNDS=400 build/host_race.elf
echo "== ping: PING every 1 ms while two tasks send";                 WSURI=wss://127.0.0.1:8445/ocpp ROUNDS=60 build/host_race.elf
echo "== errormsg: the error function from a sender and the client task at once"
(cd errormsg && idf.py -B build build > build.log 2>&1) || { tail -20 errormsg/build.log; exit 1; }
errormsg/build/host_race_errormsg.elf
sleep 1; echo "server-side errors (expect only err=none):"; grep -o 'err=[^=]*' ping.log | sed 's/ text$//' | sort | uniq -c
