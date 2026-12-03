#!/bin/bash
# For every store plugin with a claims build: control dump, pluginval (strictness 5), claim checks.
#   ONLY="nova-heat nova-sub" ./run_all.sh     SKIP_PLUGINVAL=1 ./run_all.sh
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; HERE="$ROOT/_tests/claims"; LOG="$HERE/logs"
HOST="$HERE/build/NovaClaims_artefacts/Release/NovaClaims"
PV="$HOME/Nova/vendor/pluginval/pluginval.app/Contents/MacOS/pluginval"
SUM="$LOG/summary.txt"; : > "$SUM"
while IFS='|' read -r id dir target product bundle; do
  [ -z "$id" ] && continue
  [ -n "$ONLY" ] && [[ " $ONLY " != *" $id "* ]] && continue
  vst="$ROOT/$dir/build-claims/${target}_artefacts/Release/VST3/$product.vst3"
  [ -d "$vst" ] || vst=$(ls -d "$ROOT/$dir"/build-claims/*_artefacts/Release/VST3/*.vst3 2>/dev/null | head -1)
  if [ ! -d "$vst" ]; then printf "%-16s NOT BUILT\n" "$id" | tee -a "$SUM"; continue; fi
  "$HOST" --dump "$vst" > "$LOG/params-$id.txt" 2>&1
  pv="skipped"
  if [ -z "$SKIP_PLUGINVAL" ]; then
    if "$PV" --strictness-level 5 --validate-in-process --timeout-ms 120000 --skip-gui-tests "$vst" > "$LOG/pluginval-$id.txt" 2>&1; then pv="PASS"; else pv="FAIL"; fi
  fi
  "$HOST" --run "$id" "$vst" > "$LOG/claims-$id.txt" 2>&1; rc=$?
  res=$(grep "^RESULT" "$LOG/claims-$id.txt" | awk '{print $3}'); [ -z "$res" ] && res="CRASH(rc=$rc)"
  fails=$(grep -c "  FAIL  " "$LOG/claims-$id.txt")
  printf "%-16s pluginval %-7s claims %-10s fails %s\n" "$id" "$pv" "$res" "$fails" | tee -a "$SUM"
done < "$ROOT/_shared/scripts/store_all.list"
