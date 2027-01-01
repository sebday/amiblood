#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

BLOOD="${BLOOD:-$HOME/.blood/bin/blood}"
unset BLOOD_CC
mkdir -p .build

echo "Building AmiBlood WASM island..."
"$BLOOD" build amiblood_web.bw_call -o .build/amiblood-web.wasm --emit cdylib --target wasm32-unknown-unknown --opt 3 --lto full

echo "Building amiblood.dev SSG..."
"$BLOOD" build amiblood_site.main -o .build/amiblood-site --release

echo "Generating static site -> dist/..."
rm -rf dist
./.build/amiblood-site .
mkdir -p dist/disks
cp -a disks/*.adf dist/disks/
python3 tools/cachebust_runtime.py
