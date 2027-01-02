#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.blood/bin:$PATH"
echo "=== Bloodstart ROM unit tests ==="
blood test --release -k bloodstart
echo "=== Kickstart 3.1 vs Bloodstart differential probes ==="
blood test --release -k "Kickstart vs Bloodstart"
