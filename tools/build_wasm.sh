#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

BLOOD="${BLOOD:-$HOME/.blood/bin/blood}"
unset BLOOD_CC
mkdir -p .build
"$BLOOD" build amiblood_web.bw_call -o .build/amiblood-web.wasm --emit cdylib --target wasm32-unknown-unknown --opt 3 --lto full
ls -lh .build/amiblood-web.wasm
