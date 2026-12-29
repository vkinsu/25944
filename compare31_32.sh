#!/bin/bash

set -euo pipefail
export LC_ALL=C

ROOT="$HOME/25944"
OUT="$ROOT/benchmark_31_32"

MESSAGE_COUNT=${1:-3000}
REPEATS=${2:-3}

mkdir -p "$OUT"

for n in 31 32; do
    if [ ! -x "$ROOT/task$n/server" ] ||
       [ ! -x "$ROOT/task$n/client" ]; then
        echo "ERROR: Compile task$n first"
        exit 1
    fi

    if [ -e "$ROOT/task$n/task$n.sock" ]; then
        echo "ERROR: task$n.sock exists"
        echo "Check that the server is stopped"
        exit 1
    fi
done

echo "Generating test data..."

nawk -v n="$MESSAGE_COUNT" 'BEGIN {
    abc = "abcdefghijklmnopqrstuvwxyz"
    for (i = 1; i <= n; i++) {
        for (j = 1; j <= 200; j++) {
            p = (i + j - 2) % length(abc) + 1
            printf "%s", substr(abc, p, 1)
        }
        printf "\n"
    }
}' > "$OUT/letters.in"

nawk -v n="$MESSAGE_COUNT" 'BEGIN {
    abc = "0123456789"
    for (i = 1; i <= n; i++) {
        for (j = 1; j <= 200; j++) {
            p = (i + j - 2) % length(abc) + 1
            printf "%s", substr(abc, p, 1)
        }
        printf "\n"
    }
}' > "$OUT/digits.in"

tr '[:lower:]' '[:upper:]' < "$OUT/letters.in" |
    tr -cd 'A-Z' > "$OUT/letters.expected"

tr -cd '0-9' < "$OUT/digits.in" > "$OUT/digits.expected"

B1=$(wc -c < "$OUT/letters.in")
B2=$(wc -c < "$OUT/digits.in")
TOTAL=$((B1 + B2))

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

run_test()
{
    local task="$1"
    local run="$2"
    local path="$ROOT/task$task"
    local label="task${task}_run${run}"
    local output="$OUT/$label.out"
    local actual=0
    local c1 c2 i

    echo "Testing task$task, run $run..."

    (
        cd "$path"
        exec ./server
    ) > "$output" 2> "$OUT/$label.log" &

    server_pid=$!

    for ((i=0; i<50; i++)); do
        if [ -S "$path/task$task.sock" ]; then
            break
        fi

        if ! kill -0 "$server_pid" 2>/dev/null; then
            echo "FAIL: Server did not start"
            cat "$OUT/$label.log"
            exit 1
        fi

        sleep 0.1
    done

    if [ ! -S "$path/task$task.sock" ]; then
        echo "FAIL: Server startup timeout"
        exit 1
    fi

    TIMEFORMAT='%3R'

    {
        time {
            (
                cd "$path"
                exec ./client < "$OUT/letters.in" > /dev/null
            ) 2> "$OUT/$label.client1.log" &
            c1=$!

            (
                cd "$path"
                exec ./client < "$OUT/digits.in" > /dev/null
            ) 2> "$OUT/$label.client2.log" &
            c2=$!

            wait "$c1"
            wait "$c2"

            for ((i=0; i<4000; i++)); do
                actual=$(wc -c < "$output")

                if [ "$actual" -ge "$TOTAL" ]; then
                    break
                fi

                sleep 0.01
            done
        }
    } 2> "$OUT/$label.time"

    local elapsed
    elapsed=$(tail -n 1 "$OUT/$label.time")

    cleanup

    if [ "$actual" -ne "$TOTAL" ]; then
        echo "FAIL: Incorrect output size ($actual / $TOTAL)"
        exit 1
    fi

    tr -cd 'A-Z' < "$output" > "$OUT/$label.letters"
    tr -cd '0-9' < "$output" > "$OUT/$label.digits"

    if ! cmp -s "$OUT/letters.expected" "$OUT/$label.letters"; then
        echo "FAIL: Letters differ"
        exit 1
    fi

    if ! cmp -s "$OUT/digits.expected" "$OUT/$label.digits"; then
        echo "FAIL: Digits differ"
        exit 1
    fi

    if [ "$(wc -l < "$output")" -ne "$((MESSAGE_COUNT * 2))" ]; then
        echo "FAIL: Incorrect line count"
        exit 1
    fi

    printf '%s\t%s\t%s\n' "$task" "$run" "$elapsed" >> "$OUT/times.tsv"

    echo "PASS: task$task, run $run, $elapsed seconds"
}

printf 'Task\tRun\tSeconds\n' > "$OUT/times.tsv"

echo "Messages per client: $MESSAGE_COUNT"
echo "Total bytes: $TOTAL"
echo "Repeats: $REPEATS"
echo

for ((i=1; i<=REPEATS; i++)); do
    if ((i % 2 == 1)); then
        run_test 31 "$i"
        run_test 32 "$i"
    else
        run_test 32 "$i"
        run_test 31 "$i"
    fi
done

echo
echo "========== RESULTS =========="

nawk 'NR > 1 {
    sum[$1] += $3
    count[$1]++
}
END {
    a = sum[31] / count[31]
    b = sum[32] / count[32]

    printf "Task 31 (poll): %.3f seconds\n", a
    printf "Task 32 (SIGIO): %.3f seconds\n", b

    if (a < b)
        printf "Task 31 was %.2f times faster\n", b / a
    else if (b < a)
        printf "Task 32 was %.2f times faster\n", a / b
    else
        print "Equal performance"
}' "$OUT/times.tsv"

echo
echo "ALL TESTS PASSED"
echo "Results saved in $OUT"
