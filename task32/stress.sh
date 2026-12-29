#!/bin/sh

set -eu

cd "$HOME/25944/task32"
mkdir -p test

server_pid=
client1_pid=
client2_pid=

cleanup()
{
    for pid in "$client1_pid" "$client2_pid" "$server_pid"; do
        if [ -n "$pid" ]; then
            kill -TERM "$pid" 2>/dev/null || :
            wait "$pid" 2>/dev/null || :
        fi
    done
}

trap cleanup 0
trap 'exit 1' 1 2 3 15

run_test()
{
    count=$1

    letters="test/letters_${count}.txt"
    digits="test/digits_${count}.txt"
    output="test/output_${count}.txt"
    log="test/server_${count}.log"

    echo "Generating $count messages for each client..."

    nawk -v n="$count" 'BEGIN {
        abc = "abcdefghijklmnopqrstuvwxyz"

        for (i = 1; i <= n; i++) {
            for (j = 1; j <= 200; j++)
                printf "%s", substr(abc, (i + j) % 26 + 1, 1)

            printf "\n"
        }
    }' > "$letters"

    nawk -v n="$count" 'BEGIN {
        numbers = "0123456789"

        for (i = 1; i <= n; i++) {
            for (j = 1; j <= 200; j++)
                printf "%s", substr(numbers, (i + j) % 10 + 1, 1)

            printf "\n"
        }
    }' > "$digits"

    if [ -e task32.sock ]; then
        echo "Socket already exists. Stop the previous server."
        exit 1
    fi

    echo "Starting server..."

    ./server > "$output" 2> "$log" &
    server_pid=$!

    attempt=0

    while ! grep "Server is waiting for clients" "$log" >/dev/null 2>&1; do
        attempt=$((attempt + 1))

        if [ "$attempt" -ge 5 ]; then
            echo "Server failed to start."
            cat "$log"
            exit 1
        fi

        sleep 1
    done

    echo "Starting two clients..."

    ./client < "$letters" &
    client1_pid=$!

    ./client < "$digits" &
    client2_pid=$!

    wait "$client1_pid"
    client1_pid=

    wait "$client2_pid"
    client2_pid=

    kill -TERM "$server_pid"
    wait "$server_pid"
    server_pid=

    echo "Checking received data..."

    tr -cd 'A-Z' < "$output" > test/received_letters.txt
    tr -cd '0-9' < "$output" > test/received_digits.txt

    tr -d '\n' < "$letters" |
        tr '[:lower:]' '[:upper:]' > test/expected_letters.txt

    tr -d '\n' < "$digits" > test/expected_digits.txt

    if ! cmp test/expected_letters.txt test/received_letters.txt; then
        echo "FAIL: letters were lost or changed."
        exit 1
    fi

    if ! cmp test/expected_digits.txt test/received_digits.txt; then
        echo "FAIL: digits were lost or changed."
        exit 1
    fi

    expected_bytes=$((count * 402))
    actual_bytes=$(wc -c < "$output")
    actual_lines=$(wc -l < "$output")

    if [ "$actual_bytes" -ne "$expected_bytes" ]; then
        echo "FAIL: unexpected output size."
        exit 1
    fi

    if [ "$actual_lines" -ne $((count * 2)) ]; then
        echo "FAIL: incorrect number of newline characters."
        exit 1
    fi

    echo "PASS: $((count * 2)) messages"
    echo "Received bytes: $actual_bytes"
    echo "No data loss detected."
    echo
}

run_test 60
run_test 1000

echo "ALL TESTS PASSED"
