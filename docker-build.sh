#!/usr/bin/env bash
set -euo pipefail

IMAGE_NAME="${IMAGE_NAME:-iizi-wifi-builder:latest}"
CACHE_VOLUME="${CACHE_VOLUME:-iizi-wifi-pio-cache}"

if ! docker image inspect "$IMAGE_NAME" >/dev/null 2>&1; then
  docker build -t "$IMAGE_NAME" .
fi

if [ "$#" -eq 0 ]; then
  set -- run
fi

exec docker run --rm \
  -v "$PWD:/workspace" \
  -v "${CACHE_VOLUME}:/root/.platformio" \
  "$IMAGE_NAME" "$@"
