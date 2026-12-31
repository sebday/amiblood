#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.blood/bin:$PATH"
exec blood test --release \
  -k "OctaMED boots" \
  -k "DeluxePaint V boots" \
  -k "disk save overlay persists Galaga" \
  -k "State of the Art boots" \
  -k "Jesus on Es boots" \
  -k "Nexus 7 boots"
