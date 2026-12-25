#!/bin/bash
set -e
export LC_ALL=C
cd "$(dirname "$0")"

benchmark() (
    lab_dir=$PWD
    make
    work=$(mktemp -d /tmp/socket-bench.XXXXXX)
    server_pid=
    cleanup() {
        if [ -n "$server_pid" ]; then
            kill "$server_pid" 2>/dev/null || true
            wait "$server_pid" 2>/dev/null || true
        fi
        cd /tmp
        rm -f "$work/A" "$work/B" "$work/output" "$work/$1.sock"
        rmdir "$work"
    }
    trap 'cleanup "$1"' EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    cd "$work"

    for label in A B; do
        for (( number=1; number<=10000; ++number )); do
            printf 'Client %s: message %05d abcDef0123456789\n' "$label" "$number"
        done >"$label"
    done
    expected=$(( $(wc -c <A) + $(wc -c <B) ))

    "$lab_dir/server" >output &
    server_pid=$!
    deadline=$((SECONDS + 5))
    until [ -S "$1.sock" ]; do
        if ! kill -0 "$server_pid" 2>/dev/null || (( SECONDS >= deadline )); then
            echo "$1: server did not start" >&2
            exit 1
        fi
        sleep 0.01
    done

    TIMEFORMAT="$1: %3R seconds"
    time {
        "$lab_dir/client" <A &
        first=$!
        "$lab_dir/client" <B &
        second=$!
        wait "$first"
        wait "$second"

        deadline=$((SECONDS + 5))
        while [ "$(wc -c <output)" -lt "$expected" ]; do
            if ! kill -0 "$server_pid" 2>/dev/null || (( SECONDS >= deadline )); then
                echo "$1: incomplete server output" >&2
                exit 1
            fi
            sleep 0.01
        done
    }
    if [ "$(wc -c <output)" -ne "$expected" ] ||
        [ "$(wc -l <output)" -ne 20000 ] ||
        grep -q '[a-z]' output; then
        echo "$1: unexpected server output" >&2
        exit 1
    fi
    echo "$1: received 20000 lines"
)

benchmark "${PWD##*/}"
