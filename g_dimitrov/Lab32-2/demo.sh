#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"

lines=${1:-30}
unset LAB_DEMO_DELAY

if [ "$#" -eq 0 ]; then
    export LAB_DEMO_DELAY=1
fi

case "$lines" in
    ''|*[!0-9]*)
        echo "Использование: $0 [число_строк]" >&2
        exit 1
        ;;
esac

if [ "$lines" -le 0 ]; then
    echo "Число строк должно быть положительным." >&2
    exit 1
fi

make >&2

if [ -e task32.sock ] || [ -L task32.sock ]; then
    echo "Сокет task32.sock уже существует. Проверьте, запущен ли сервер." >&2
    exit 1
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/lab32.XXXXXX")
server_pid=
x_pid=
y_pid=
x_writer=
y_writer=

cleanup() {
    for pid in "$x_writer" "$y_writer" "$x_pid" "$y_pid" "$server_pid"; do
        if [ -n "$pid" ]; then
            kill "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null || true
        fi
    done
    rm -rf "$work"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if command -v nawk >/dev/null 2>&1; then
    awk_cmd=nawk
else
    awk_cmd=awk
fi

"$awk_cmd" -v n="$lines" 'BEGIN {
    for (i = 1; i <= n; i++)
        print i
}' > "$work/x.txt"

"$awk_cmd" -v n="$lines" '
    function letters(i, word, alphabet) {
        alphabet = "abcdefghijklmnopqrstuvwxyz"
        word = ""
        while (i > 0) {
            i--
            word = substr(alphabet, i % 26 + 1, 1) word
            i = int(i / 26)
        }
        return word
    }
    BEGIN {
        for (i = 1; i <= n; i++)
            print letters(i)
    }
' > "$work/y.txt"

mkfifo "$work/x.fifo" "$work/y.fifo"

printf '=== Лабораторная № 32 (AIO): X — числа, Y — буквы ===\n'
./server 2 &
server_pid=$!

for i in 1 2 3 4 5; do
    if [ -S task32.sock ]; then
        break
    fi
    if ! kill -0 "$server_pid" 2>/dev/null; then
        echo "Не удалось запустить сервер." >&2
        exit 1
    fi
    sleep 1
done

if [ ! -S task32.sock ]; then
    echo "Сервер не создал сокет за отведённое время." >&2
    exit 1
fi
sleep 1

LAB_READY_FILE="$work/x.ready" ./client X < "$work/x.fifo" &
x_pid=$!
exec 3>"$work/x.fifo"

LAB_READY_FILE="$work/y.ready" ./client Y < "$work/y.fifo" 3>&- &
y_pid=$!
exec 4>"$work/y.fifo"

for i in 1 2 3 4 5; do
    if [ -f "$work/x.ready" ] && [ -f "$work/y.ready" ]; then
        break
    fi
    if ! kill -0 "$x_pid" 2>/dev/null || ! kill -0 "$y_pid" 2>/dev/null; then
        echo "Не удалось подключить клиента." >&2
        exit 1
    fi
    sleep 1
done

if [ ! -f "$work/x.ready" ] || [ ! -f "$work/y.ready" ]; then
    echo "Клиенты не подключились за отведённое время." >&2
    exit 1
fi

cat "$work/x.txt" >&3 4>&- &
x_writer=$!

cat "$work/y.txt" >&4 3>&- &
y_writer=$!

exec 3>&- 4>&-

wait "$x_writer"
x_writer=
wait "$y_writer"
y_writer=
wait "$x_pid"
x_pid=
wait "$y_pid"
y_pid=
wait "$server_pid"
server_pid=