#!/usr/bin/env bash
# Assemble the website (home + configurator + guide) into a folder for GitHub Pages.
# Usage: scripts/build-site.sh <output dir> [label] [release files dir]
#   label (e.g. "DEV abc1234") adds a corner badge; the release files dir (from package-release.sh)
#   fills the firmware size, SHA-256 and zip size on the Downloads page.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:?output dir}"; LABEL="${2:-}"; DIST="${3:-}"
rm -rf "$OUT"; mkdir -p "$OUT/configurator" "$OUT/guide"
cp "$ROOT/website/index.html" "$OUT/index.html"
cp "$ROOT/configurator/knobix-configurator.html" "$OUT/configurator/index.html"
cp "$ROOT/docs/user-guide/index.html" "$OUT/guide/index.html"
V="$(cat "$ROOT/VERSION")"; BIN_SIZE="—"; BIN_SHA="—"; ZIP_KB="—"
if [ -n "$DIST" ] && [ -f "$DIST/knobix_v$V.bin" ]; then
  BIN_SIZE="$(stat -c %s "$DIST/knobix_v$V.bin" | sed ':a;s/\B[0-9]\{3\}\>/ &/;ta')"
  BIN_SHA="$(sha256sum "$DIST/knobix_v$V.bin" | cut -d' ' -f1)"
  ZIP_KB="$(( ($(stat -c %s "$DIST/knobix-v$V.zip") + 512) / 1024 ))"
fi
sed -i -e "s/{{VERSION}}/$V/g" -e "s/{{DATE}}/$(date -u '+%-d %b %Y')/g" -e "s/{{BIN_SIZE}}/$BIN_SIZE/g" \
       -e "s/{{BIN_SHA}}/$BIN_SHA/g" -e "s/{{ZIP_KB}}/$ZIP_KB/g" "$OUT/index.html"
if [ -n "$LABEL" ]; then
  BADGE="<div style=\"position:fixed;right:10px;bottom:10px;z-index:99999;font:600 11px/1 ui-monospace,monospace;letter-spacing:.06em;background:#ffd21f;color:#000;padding:6px 9px;border-radius:6px;pointer-events:none\">${LABEL}</div>"
  for f in "$OUT/index.html" "$OUT/configurator/index.html" "$OUT/guide/index.html"; do
    python3 - "$f" "$BADGE" "$OUT/index.html" <<'PY'
import sys
p,b,home=sys.argv[1:4]; s=open(p,encoding='utf-8').read()
if p==home:  # badge on the home page only (configurator and guide open inside it)
  i=s.rfind('</body>'); s=s[:i]+b+'\n'+s[i:] if i>=0 else s+b
s=s.replace('<head>','<head>\n<meta name="robots" content="noindex">',1)
open(p,'w',encoding='utf-8').write(s)
PY
  done
fi
echo "Site ready in $OUT"
