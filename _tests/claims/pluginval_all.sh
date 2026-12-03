#!/bin/bash
# pluginval (strictness 5) on every claims build; waits for builds still in progress. Results: logs/pluginval-<id>.txt + logs/pluginval_summary.txt
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; LOG="$ROOT/_tests/claims/logs"
PV="$HOME/Nova/vendor/pluginval/pluginval.app/Contents/MacOS/pluginval"
: > "$LOG/pluginval_summary.txt"
while IFS='|' read -r id dir target product bundle; do
  [ -z "$id" ] && continue
  for i in $(seq 240); do grep -qE "(built|FAILED) $id( |$)" "$LOG/build_all.txt" && break; sleep 30; done
  vst=$(ls -d "$ROOT/$dir"/build-claims/*_artefacts/Release/VST3/*.vst3 2>/dev/null | head -1)
  if [ -z "$vst" ]; then echo "$id NOT-BUILT" >> "$LOG/pluginval_summary.txt"; continue; fi
  if "$PV" --strictness-level 5 --validate-in-process --skip-gui-tests --timeout-ms 300000 "$vst" > "$LOG/pluginval-$id.txt" 2>&1; then r=PASS; else r=FAIL; fi
  echo "$id $r" >> "$LOG/pluginval_summary.txt"
done < "$ROOT/_shared/scripts/store_all.list"
echo done >> "$LOG/pluginval_summary.txt"
