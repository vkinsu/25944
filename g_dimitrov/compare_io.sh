#!/usr/bin/env bash
set -eu
export LC_ALL=C

cd "$(dirname "$0")"

lines=${1:-30}
quiet=0

if [ "$#" -ge 2 ]; then
    if [ "$2" = "--quiet" ] && [ "$#" -eq 2 ]; then
        quiet=1
    else
        echo "Использование: $0 [строк_на_клиента] [--quiet]" >&2
        exit 1
    fi
fi

case "$lines" in
    ''|*[!0-9]*)
        echo "Использование: $0 [строк_на_клиента] [--quiet]" >&2
        exit 1
        ;;
esac

if [ "$lines" -le 0 ]; then
    echo "Число строк должно быть положительным." >&2
    exit 1
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/labcompare.XXXXXX")
running_pid=
watchdog_pid=

cleanup() {
    if [ -n "$watchdog_pid" ]; then
        kill "$watchdog_pid" 2>/dev/null || true
        wait "$watchdog_pid" 2>/dev/null || true
    fi

    if [ -n "$running_pid" ]; then
        kill "$running_pid" 2>/dev/null || true
        wait "$running_pid" 2>/dev/null || true
    fi

    rm -rf "$work"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

run_lab() {
    lab=$1
    method=$2

    echo "Запуск $lab ($method)..." >&2
    bash "$lab/demo.sh" "$lines" > "$work/$lab.log" &
    running_pid=$!

    (
        timer=
        trap 'if [ -n "$timer" ]; then kill "$timer" 2>/dev/null || true; fi; exit 0' TERM
        sleep 120 &
        timer=$!
        wait "$timer"
        echo "$lab: превышено время ожидания." >&2
        kill "$running_pid" 2>/dev/null || true
    ) &
    watchdog_pid=$!

    status=0
    wait "$running_pid" || status=$?
    running_pid=

    kill "$watchdog_pid" 2>/dev/null || true
    wait "$watchdog_pid" 2>/dev/null || true
    watchdog_pid=

    if [ "$status" -ne 0 ]; then
        echo "$lab завершилась с ошибкой (код $status)." >&2
        tail -5 "$work/$lab.log" >&2
        return 1
    fi

    x=$(grep -c '^X: ' "$work/$lab.log" || true)
    y=$(grep -c '^Y: ' "$work/$lab.log" || true)

    if [ "$x" -ne "$lines" ] || [ "$y" -ne "$lines" ]; then
        echo "$lab: неверное количество строк (X=$x, Y=$y)." >&2
        return 1
    fi

    elapsed=$(sed -n \
        -e "s/^$lab ($method) elapsed time: \([0-9][0-9.]*\) s$/\1/p" \
        -e "s/^$lab ($method) время выполнения: \([0-9][0-9.]*\) с$/\1/p" \
        "$work/$lab.log")

    case "$elapsed" in
        ''|*[!0-9.]*)
            echo "$lab: не удалось прочитать время выполнения." >&2
            return 1
            ;;
    esac

    if [ "$quiet" -eq 0 ]; then
        printf '\n--- Вывод %s (%s) ---\n' "$lab" "$method"
        sed 's/ elapsed time: \([0-9.]*\) s$/ время выполнения: \1 с/' \
            "$work/$lab.log"
    fi
}

run_lab Lab31 poll
time31=$elapsed

run_lab Lab32 AIO
time32=$elapsed

if command -v nawk >/dev/null 2>&1; then
    awk_cmd=nawk
else
    awk_cmd=awk
fi

printf '\nСообщений от каждого клиента: %s\n' "$lines"
printf 'Lab31 (poll):  %s с\n' "$time31"
printf 'Lab32 (AIO):   %s с\n' "$time32"

"$awk_cmd" -v a="$time31" -v b="$time32" 'BEGIN {
    if (a == b) {
        print "Время одинаковое с точностью замера."
    } else if (a < b) {
        printf "Lab31 быстрее на %.6f с (на %.2f%% меньше времени).\n",
               b-a, (b-a)*100/b
    } else {
        printf "Lab32 быстрее на %.6f с (на %.2f%% меньше времени).\n",
               a-b, (a-b)*100/a
    }
}'