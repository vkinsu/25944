#!/bin/sh
set -eu
cd "$(dirname "$0")"
make
cd task32
BOTH=1 sh demo.sh "$@"
