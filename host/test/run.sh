#!/usr/bin/env bash
# Runs the host CLI against mock_board.py. No hardware needed.  Usage: host/test/run.sh
set -u
cd "$(dirname "$0")/.."
PORT=8999
python3 test/mock_board.py --http-port $PORT > /tmp/grokface-mock.out 2>&1 &
MOCK=$!
trap 'kill $MOCK 2>/dev/null' EXIT
for i in $(seq 50); do grep -q PTY= /tmp/grokface-mock.out && break; sleep 0.1; done
PTY=$(sed -n 's/^PTY=//p' /tmp/grokface-mock.out)
sleep 0.3
unset GROKFACE_HOST GROKFACE_TOKEN
fail=0
check() {  # check "name" expected-exit expected-regex -- command...
  local name=$1 want=$2 re=$3; shift 4
  local out code; out=$("$@" 2>&1); code=$?
  if [[ $code == "$want" ]] && grep -Eq -- "$re" <<<"$out"; then echo "PASS  $name"
  else echo "FAIL  $name (exit $code)"; echo "$out" | sed 's/^/      /'; fail=1; fi
}
U=(--direct --port "$PTY" --http-port 1)
check "help"                        0 "wifi setup"              -- ./grokface --help
check "usb face"                    0 '"ack":"excited"'         -- ./grokface excited hi "${U[@]}"
check "usb wifi status (off)"       0 "Wi-Fi is off"            -- ./grokface wifi status "${U[@]}"
check "usb wifi scan"               0 "HomeNet"                 -- ./grokface wifi scan "${U[@]}"
check "usb wifi setup wrong pass"   1 "password did not work"   -- env GROKFACE_WIFI_PASSWORD=wrongpass ./grokface wifi setup --ssid HomeNet "${U[@]}"
check "usb wifi setup"              0 "This computer can reach"    -- env GROKFACE_WIFI_PASSWORD=goodpass1 ./grokface wifi setup --ssid HomeNet --name grokface "${U[@]}"
check "usb wifi status (on)"        0 "Status    connected"     -- ./grokface wifi status "${U[@]}"
check "wifi face via --host"        0 '"ack":"oooh"'            -- ./grokface --host 127.0.0.1:$PORT oooh
check "wifi face via env"           0 '"ack":"smirk"'           -- env GROKFACE_HOST=127.0.0.1:$PORT ./grokface smirk "with text"
check "wifi motion"                 0 '"ack":"motion"'          -- ./grokface motion bounce --host 127.0.0.1:$PORT
check "wifi status over net"        0 "over Wi-Fi"              -- ./grokface wifi status --host 127.0.0.1:$PORT
check "wifi_set refused over net"   1 "usb_only"                -- ./grokface raw '{"cmd":"wifi_set","ssid":"x"}' --host 127.0.0.1:$PORT
check "--usb beats GROKFACE_HOST"   0 '"ack":"nervous"'         -- env GROKFACE_HOST=nowhere.invalid ./grokface nervous --usb "${U[@]}"
# A name that does not exist. Skipped where DNS answers every name (some sandboxes and captive networks).
if ! getent hosts nowhere.invalid >/dev/null 2>&1; then
check "unknown host message"        1 "Could not find"          -- ./grokface done --host nowhere.invalid
fi
check "nothing listening message"   1 "did not accept"          -- ./grokface done --host 127.0.0.1:9
check "curl example"                0 '"ack": ?"excited"'       -- curl -s -X POST http://127.0.0.1:$PORT/cmd -H 'Content-Type: application/json' -d '{"state":"excited","text":"Hi from curl"}'
check "usb wifi setup with token"   0 "--token s3cret"          -- env GROKFACE_WIFI_PASSWORD=goodpass1 ./grokface wifi setup --ssid HomeNet --token s3cret "${U[@]}"
check "token missing"               1 "wants a token"           -- ./grokface done --host 127.0.0.1:$PORT
check "token given"                 0 '"ack":"done"'            -- ./grokface done --host 127.0.0.1:$PORT --token s3cret
check "check over usb"              0 "All faces stayed"        -- ./grokface check "${U[@]}"
check "check over wifi"             0 "All faces stayed"        -- ./grokface check --host 127.0.0.1:$PORT --token s3cret
check "usb wifi forget"             0 "forgot"                  -- ./grokface wifi forget "${U[@]}"
kill $MOCK 2>/dev/null; wait $MOCK 2>/dev/null
# The 0.3.0 bug: faces sent over Wi-Fi were accepted, then dropped straight back to idle. check must catch it.
python3 test/mock_board.py --http-port $PORT --revert-bug > /tmp/grokface-mock.out 2>&1 &
MOCK=$!
for i in $(seq 50); do curl -s -m1 http://127.0.0.1:$PORT/status >/dev/null && break; sleep 0.1; done
check "check catches revert bug"    1 "FAIL  sent excited"      -- ./grokface check --host 127.0.0.1:$PORT
kill $MOCK 2>/dev/null; wait $MOCK 2>/dev/null
# Buzz commands need firmware 0.3.2. Older firmware gets a clear "flash it" message.
python3 test/mock_board.py --http-port $PORT --version 0.3.1 > /tmp/grokface-mock.out 2>&1 &
MOCK=$!
for i in $(seq 50); do curl -s -m1 http://127.0.0.1:$PORT/status >/dev/null && break; sleep 0.1; done
check "buzz on old firmware"        1 "0.3.2 or newer"          -- ./grokface buzz --host 127.0.0.1:$PORT
kill $MOCK 2>/dev/null; wait $MOCK 2>/dev/null
python3 test/mock_board.py --http-port $PORT --version 0.3.2 > /tmp/grokface-mock.out 2>&1 &
MOCK=$!
for i in $(seq 50); do curl -s -m1 http://127.0.0.1:$PORT/status >/dev/null && break; sleep 0.1; done
H=(--host 127.0.0.1:$PORT)
check "buzz default"                0 '"pattern":"tap"'         -- ./grokface buzz "${H[@]}"
check "buzz alias"                  0 '"pattern":"double"'      -- ./grokface buzz needs_you "${H[@]}"
check "buzz unknown"                1 "unknown buzz"            -- ./grokface buzz kazoo "${H[@]}"
check "buzz volume"                 0 "Volume 30 of 100"        -- ./grokface buzz volume 30 "${H[@]}"
check "buzz haptic"                 0 "not fitted"              -- ./grokface buzz haptic on "${H[@]}"
check "buzz tone"                   0 '"hz":1800'               -- ./grokface buzz tone --hz 1800 --ms 90 "${H[@]}"
check "face with buzz"              0 '"ack":"done"'            -- ./grokface done "shipped" --buzz chirp "${H[@]}"
check "buzz test"                   0 "done with a chirp"           -- ./grokface buzz test --delay 0.05 "${H[@]}"
check "board heard them"            0 '"buzzes": \["tap", "double", "tone", "chirp", "tap", "chirp", "double", "alert", "long", "hello", "double", "chirp"\]' -- curl -s http://127.0.0.1:$PORT/mock/log
kill $MOCK 2>/dev/null; wait $MOCK 2>/dev/null
check "relay and MCP tests"         0 "OK"                      -- python3 relay/test_relay.py
exit $fail
