#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
cmake -S . -B build -DBUILD_SERVER=ON -DBUILD_GUI=ON
cmake --build build --parallel 4
./certificate.sh data
./build/chat-server 127.0.0.1 45454 data &
server=$!
cleanup() {
    kill -TERM "$server" 2>/dev/null || true
    wait "$server" || true
}
trap cleanup EXIT
sleep 0.3
kill -0 "$server" 2>/dev/null || exit 1
./build/SocketChat &
first=$!
./build/SocketChat &
second=$!
wait "$first" || true
wait "$second" || true
