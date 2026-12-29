#!/bin/sh

set -eu

cd "$HOME/25944/task31"

if [ -e task31.sock ]; then
    echo "Stop the previous server first."
    exit 1
fi

mkdir -p test

server_pid=
first_pid=

cleanup()
{
    if [ -n "$first_pid" ]; then
        kill "$first_pid" 2>/dev/null || :
        wait "$first_pid" 2>/dev/null || :
    fi

    if [ -n "$server_pid" ]; then
        kill "$server_pid" 2>/dev/null || :
        wait "$server_pid" 2>/dev/null || :
    fi
}

trap cleanup 0

./server > test/overlap_output.txt 2> test/overlap.log &
server_pid=$!

sleep 1

echo "Starting first client..."

(printf 'first-start\n'; sleep 8; printf 'first-finish\n') | ./client &
first_pid=$!

sleep 1

echo "Starting second client..."
printf 'second-working\n' | ./client

if ! kill -0 "$first_pid" 2>/dev/null; then
    echo "FAIL: First client already finished."
    exit 1
fi

if ! grep 'SECOND-WORKING' test/overlap_output.txt >/dev/null; then
    echo "FAIL: Second client was not served."
    exit 1
fi

if grep 'FIRST-FINISH' test/overlap_output.txt >/dev/null; then
    echo "FAIL: First client already finished sending."
    exit 1
fi

echo "PASS: Second client was served while first was connected."

wait "$first_pid"
first_pid=

sleep 1

if grep 'FIRST-FINISH' test/overlap_output.txt >/dev/null; then
    echo "PASS: First client also finished successfully."
else
    echo "FAIL: First client data is missing."
    exit 1
fi

echo "ALL CONCURRENCY TESTS PASSED"
