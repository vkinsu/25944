#!/bin/bash
set -e

cd "$(dirname "$0")"
make
lab_dir=$PWD
demo_dir=$(mktemp -d /tmp/lab32-demo.XXXXXX)
cd "$demo_dir"

"$lab_dir/server" >output &
server_pid=$!
cleanup() {
    kill "$server_pid" 2>/dev/null || true
    wait "$server_pid" 2>/dev/null || true
    rm -f lab32.sock output
    cd /tmp && rmdir "$demo_dir"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

for attempt in 1 2 3 4 5; do
    [ -S lab32.sock ] && break
    sleep 1
done
if [ ! -S lab32.sock ]; then
    echo "Server did not start" >&2
    exit 1
fi

send_messages() {
    for number in {1..100}; do
        printf 'Client %s: message %03d\n' "$1" "$number"
    done
}

echo "Sending 100 messages from each client..."
send_messages A | "$lab_dir/client" &
first=$!
send_messages B | "$lab_dir/client" &
second=$!
wait "$first"
wait "$second"

for attempt in 1 2 3 4 5; do
    [ "$(wc -l <output)" -ge 200 ] && break
    sleep 1
done
cat output
if [ "$(wc -l <output)" -ne 200 ]; then
    echo "Expected 200 lines from the server" >&2
    exit 1
fi
echo "Received 200 lines."
