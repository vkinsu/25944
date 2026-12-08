#!/bin/sh
set -eu

cd "$(dirname "$0")"
for binary in server client1 client2; do
    if [ ! -f "$binary" ] || [ ! -x "$binary" ]; then
        printf 'error. solve: make in 31task.\n' "$binary" >&2
        exit 1
    fi
done

dir=$(mktemp -d /tmp/31task-demo.XXXXXX)
sock=$dir/s
server_pid=
client1_pid=
client2_pid=

cleanup() {
    for pid in "$client1_pid" "$client2_pid" "$server_pid"; do
        if [ -n "$pid" ]; then
            kill -TERM "$pid" 2>/dev/null || :
            wait "$pid" 2>/dev/null || :
        fi
    done
    rm -f "$sock"
    rmdir "$dir"
}
trap cleanup 0
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

./server --demo "$sock" &
server_pid=$!

while [ ! -S "$sock" ]; do
    sleep 0.05
done

./client1 "$sock" &
client1_pid=$!
./client2 "$sock" &
client2_pid=$!
wait "$client1_pid"
client1_pid=
wait "$client2_pid"
client2_pid=
wait "$server_pid"
server_pid=
