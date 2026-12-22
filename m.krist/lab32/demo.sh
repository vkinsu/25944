#!/bin/sh

./server "$@" &
server_pid=$!

sleep 1

pids=""

for i in 1 2 3
do
    (
        for j in 1 2 3 4 5 6 7 8 9 10
        do
            echo "hello from client $i message $j"
            sleep 1
        done
    ) | ./client "$@" &

    pids="$pids $!"
done

wait $pids
kill "$server_pid"
wait "$server_pid" 2>/dev/null
