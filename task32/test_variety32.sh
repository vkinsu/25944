#!/bin/bash

set -euo pipefail
export LC_ALL=C

cd "$HOME/25944/task32"

DIR="test/variety32"
SOCKET="task32.sock"

mkdir -p "$DIR"

server_pid=""

cleanup()
{
    if [ -n "$server_pid" ]; then
        kill -TERM "$server_pid" 2>/dev/null || true
        wait "$server_pid" 2>/dev/null || true
        server_pid=""
    fi
}

trap cleanup EXIT
trap 'exit 1' INT TERM

start_server()
{
    label=$1

    if [ -e "$SOCKET" ]; then
        echo "ERROR: task32.sock already exists"
        echo "Stop the old server before running tests"
        exit 1
    fi

    ./server > "$DIR/$label.out" 2> "$DIR/$label.log" &
    server_pid=$!

    for ((i=0; i<50; i++)); do
        if [ -S "$SOCKET" ]; then
            sleep 0.1
            return
        fi

        if ! kill -0 "$server_pid" 2>/dev/null; then
            echo "ERROR: Server failed to start"
            cat "$DIR/$label.log"
            exit 1
        fi

        sleep 0.1
    done

    echo "ERROR: Server startup timeout"
    exit 1
}

wait_output()
{
    output=$1
    local expected=$2

    for ((i=0; i<600; i++)); do
        actual=$(wc -c < "$output")

        if [ "$actual" -ge "$expected" ]; then
            return
        fi

        sleep 0.1
    done

    echo "FAIL: Output timeout ($actual / $expected bytes)"
    exit 1
}

stop_server()
{
    cleanup

    if [ -e "$SOCKET" ]; then
        echo "ERROR: Socket was not removed"
        exit 1
    fi
}

single_test()
{
    label=$1
    input="$DIR/$label.in"
    expected="$DIR/$label.expected"

    tr '[:lower:]' '[:upper:]' < "$input" > "$expected"

    bytes=$(wc -c < "$expected")

    start_server "$label"

    ./client < "$input" > /dev/null

    wait_output "$DIR/$label.out" "$bytes"

    stop_server

    if cmp -s "$expected" "$DIR/$label.out"; then
        echo "PASS: $label ($bytes bytes)"
    else
        echo "FAIL: $label"
        exit 1
    fi
}

echo "TEST 1: Different characters"

printf 'hello world\nABC xyz 123\n!@# $%% ^&* () [] {}\nspaces and tabs\tHERE\n\nEND\n' > "$DIR/short.in"

single_test short

echo "TEST 2: No newline at EOF"

printf 'hello_without_newline_abcXYZ123' > "$DIR/no_newline.in"

single_test no_newline

echo "TEST 3: Long messages"

nawk 'BEGIN {
    abc = "AbCdEfGhIjKlMnOpQrStUvWxYz0123456789!?"
    line = ""

    for (j = 1; j <= 1000; j++) {
        p = (j - 1) % length(abc) + 1
        line = line substr(abc, p, 1)
    }

    for (i = 1; i <= 200; i++) {
        print line
    }
}' > "$DIR/long_lines.in"

single_test long_lines

echo "TEST 4: Two simultaneous clients"

nawk 'BEGIN {
    abc = "abcdefghijklmnopqrstuvwxyz"

    for (i = 1; i <= 600; i++) {
        for (j = 1; j <= 300; j++) {
            p = (i + j - 2) % length(abc) + 1
            printf "%s", substr(abc, p, 1)
        }
        printf "\n"
    }
}' > "$DIR/letters.in"

nawk 'BEGIN {
    abc = "0123456789"

    for (i = 1; i <= 600; i++) {
        for (j = 1; j <= 300; j++) {
            p = (i + j - 2) % length(abc) + 1
            printf "%s", substr(abc, p, 1)
        }
        printf "\n"
    }
}' > "$DIR/digits.in"

letters_bytes=$(wc -c < "$DIR/letters.in")
digits_bytes=$(wc -c < "$DIR/digits.in")

total=$((letters_bytes + digits_bytes))

start_server two_clients

./client < "$DIR/letters.in" > /dev/null &
c1=$!

./client < "$DIR/digits.in" > /dev/null &
c2=$!

wait "$c1"
wait "$c2"

wait_output "$DIR/two_clients.out" "$total"

stop_server

tr '[:lower:]' '[:upper:]' < "$DIR/letters.in" |
    tr -cd 'A-Z' > "$DIR/expected_letters.txt"

tr -cd '0-9' < "$DIR/digits.in" > "$DIR/expected_digits.txt"

tr -cd 'A-Z' < "$DIR/two_clients.out" > "$DIR/actual_letters.txt"

tr -cd '0-9' < "$DIR/two_clients.out" > "$DIR/actual_digits.txt"

if [ "$(wc -l < "$DIR/two_clients.out")" -ne 1200 ]; then
    echo "FAIL: two_clients (incorrect line count)"
    exit 1
fi

if cmp -s "$DIR/expected_letters.txt" "$DIR/actual_letters.txt" &&
   cmp -s "$DIR/expected_digits.txt" "$DIR/actual_digits.txt"; then
    echo "PASS: two_clients ($total bytes)"
else
    echo "FAIL: two_clients"
    exit 1
fi

echo
echo "ALL VARIETY TESTS PASSED"
echo "Results saved in $DIR"
