#!/bin/sh
set -eu
json="$IDF_PATH/components/json/cJSON"
mkdir -p build-host
cc -std=c11 -Wall -Wextra -Werror -Wno-deprecated-declarations -g -I main -I "$json" main/flight.c "$json/cJSON.c" "$@" -lm
