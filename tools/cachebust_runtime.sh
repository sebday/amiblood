#!/usr/bin/env bash
# Give unhashed blood-web runtime chunks content-hashed URLs.
set -euo pipefail
cd "$(dirname "$0")/.."

ASSETS="dist/assets"
if [ ! -d "$ASSETS" ]; then
  echo "cachebust_runtime: dist/assets is missing" >&2
  exit 1
fi

short_hash() {
  sha256sum "$1" | cut -c1-12
}

SED_ARGS=()
for name in blood-net.min.js blood-motion.min.js; do
  src="$ASSETS/$name"
  [ -f "$src" ] || continue
  digest=$(short_hash "$src")
  base="${name%.min.js}"
  out_name="${base}.${digest}.min.js"
  cp "$src" "$ASSETS/$out_name"
  SED_ARGS+=(-e "s|\./${name}|./${out_name}|g")
  echo "cachebust ${name} -> ${out_name}"
done

if [ ${#SED_ARGS[@]} -eq 0 ]; then
  echo "cachebust_runtime: no runtime siblings found" >&2
  exit 1
fi

shopt -s nullglob
boot_files=("$ASSETS"/blood-boot*.js)
if [ ${#boot_files[@]} -eq 0 ]; then
  echo "cachebust_runtime: blood-boot asset is missing" >&2
  exit 1
fi

HTML_SED_ARGS=()
for boot in "${boot_files[@]}"; do
  boot_name=$(basename "$boot")
  tmp="${boot}.tmp"
  sed "${SED_ARGS[@]}" "$boot" > "$tmp"
  if cmp -s "$boot" "$tmp"; then
    rm -f "$tmp"
    echo "cachebust_runtime: ${boot_name} has no runtime imports" >&2
    exit 1
  fi
  digest=$(short_hash "$tmp")
  new_name="blood-boot.${digest}.js"
  mv "$tmp" "$ASSETS/$new_name"
  if [ "$boot_name" != "$new_name" ]; then
    rm -f "$boot"
  fi
  HTML_SED_ARGS+=(-e "s|${boot_name}|${new_name}|g")
  echo "cachebust ${boot_name} -> ${new_name}"
done

while IFS= read -r -d '' html; do
  tmp="${html}.tmp"
  sed "${HTML_SED_ARGS[@]}" "$html" > "$tmp"
  if ! cmp -s "$html" "$tmp"; then
    mv "$tmp" "$html"
  else
    rm -f "$tmp"
  fi
done < <(find dist -type f -name '*.html' -print0)
