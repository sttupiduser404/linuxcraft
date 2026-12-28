#!/bin/sh
echo "$@" > "$(dirname "$2")/agent-args.txt"
exec sleep 600
