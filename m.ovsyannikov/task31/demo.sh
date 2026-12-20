#!/bin/sh

set -eu

cd "$(dirname "$0")"

bin=$PWD
dir=$(mktemp -d ./demo.XXXXXX)

cd "$dir"

cleanup() {
    for pid in "${a:-}" "${b:-}" "${server:-}"; do
        [ -n "$pid" ] || continue

        kill "$pid" 2>/dev/null || :
        wait "$pid" 2>/dev/null || :
    done

    rm -f one two out log socket.sock

    cd ..
    rmdir "$dir"
}

trap cleanup EXIT
trap 'exit 1' INT TERM HUP

await_line() {
    i=0

    until grep -Fxq "$1" "$2"; do
        i=$((i + 1))

        if [ "$i" -ge 100 ]; then
            echo "Timeout: $1" >&2
            cat log >&2
            exit 1
        fi

        sleep 0.05
    done
}

mkfifo one two

: > log

"$bin/server" >out 2>log &
server=$!

await_line "Server ready" log

"$bin/client" <one &
a=$!

exec 3>one

printf 'One: hello\n' >&3
await_line "ONE: HELLO" out

"$bin/client" 3>&- <two &
b=$!

exec 4>two

printf 'Two: hI\n' >&4
await_line "TWO: HI" out

printf 'One: again\n' >&3
await_line "ONE: AGAIN" out

exec 3>&-
wait "$a"
a=

printf 'Two: still here\n' >&4
await_line "TWO: STILL HERE" out

exec 4>&-
wait "$b"
b=

cat out
