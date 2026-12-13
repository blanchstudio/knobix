#!/usr/bin/env bash
# Assemble the website (home + configurator + guide) into a folder for GitHub Pages.
# Usage: scripts/build-site.sh <output dir> [label]   label (e.g. "DEV abc1234") adds a corner badge.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:?output dir}"; LABEL="${2:-}"
rm -rf "$OUT"; mkdir -p "$OUT/configurator" "$OUT/guide"
cp "$ROOT/website/index.html" "$OUT/index.html"
cp "$ROOT/configurator/knobix-configurator.html" "$OUT/configurator/index.html"
cp "$ROOT/docs/user-guide/index.html" "$OUT/guide/index.html"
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
