#!/bin/sh

OUTPUT_FILE="32_messages.txt"
TIME_FILE="32_time.txt"

if [ ! -x ./32_server ] || [ ! -x ./32_client ]; then
    echo "First compile 32_server and 32_client"
    exit 1
fi

: > "$OUTPUT_FILE"
./32_server > "$OUTPUT_FILE" 2>&1 &
SERVER_PID=$!

cleanup()
{
    kill "$SERVER_PID" 2>/dev/null
    wait "$SERVER_PID" 2>/dev/null
}

trap cleanup 0 1 2 15
sleep 1

if ! kill -0 "$SERVER_PID" 2>/dev/null; then
    echo "32_server failed to start"
    cat "$OUTPUT_FILE"
    exit 1
fi

/usr/bin/time -p sh -c '
    awk '\''BEGIN { for (i = 1; i <= 100; ++i) printf "client 1 message %03d\n", i }'\'' | ./32_client &
    CLIENT_1=$!
    awk '\''BEGIN { for (i = 1; i <= 100; ++i) printf "client 2 message %03d\n", i }'\'' | ./32_client &
    CLIENT_2=$!
    wait "$CLIENT_1"
    STATUS_1=$?
    wait "$CLIENT_2"
    STATUS_2=$?
    test "$STATUS_1" -eq 0 -a "$STATUS_2" -eq 0
' 2> "$TIME_FILE"
STATUS=$?

cleanup
trap - 0 1 2 15

cat "$TIME_FILE"
echo "Server output: $OUTPUT_FILE"
echo "Messages written: $(awk 'NR > 1 { ++count } END { print count + 0 }' "$OUTPUT_FILE")"

exit "$STATUS"
