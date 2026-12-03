#!/bin/bash
# Build + run each store plugin's own test programs (in build-claims). Skips diagnostics/dumps that need arguments.
#   ONLY="nova-swell" ./suites_all.sh
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; LOG="$ROOT/_tests/claims/logs"; SUM="$LOG/suites_summary.txt"
[ -z "$ONLY" ] && : > "$SUM"
while IFS='|' read -r id dir target product bundle; do
  [ -z "$id" ] && continue
  [ -n "$ONLY" ] && [[ " $ONLY " != *" $id "* ]] && continue
  B="$ROOT/$dir/build-claims"; [ -d "$B" ] || continue
  for t in $(grep -ohE "(add_executable|juce_add_console_app)\(([A-Za-z0-9_]+)" "$ROOT/$dir/CMakeLists.txt" "$ROOT/$dir"/*.cmake 2>/dev/null | sed -E 's/.*\(//' | sort -u); do
    case "$t" in *OfflineDiag*|*ParamDump*|*Dump|*ClickPattern*|*RealVocal*|*RealMaterial*|*TranscribeCLI*) continue;; esac
    if ! cmake --build "$B" --target "$t" -j 6 > "$LOG/suite-build-$t.log" 2>&1; then echo "$id $t BUILD-FAIL" | tee -a "$SUM"; continue; fi
    exe=$(find "$B" -type f -perm +111 -name "$t" 2>/dev/null | head -1)
    [ -z "$exe" ] && exe=$(find "$B" -type f -perm +111 -path "*$t*" -name "$t*" 2>/dev/null | grep -v "\.o$" | head -1)
    if [ -z "$exe" ]; then echo "$id $t NO-EXE" | tee -a "$SUM"; continue; fi
    ( cd "$ROOT/$dir" && perl -e 'alarm 900; exec @ARGV' "$exe" > "$LOG/suite-$t.txt" 2>&1 ); rc=$?
    last=$(grep -iE "pass|fail|ok|error" "$LOG/suite-$t.txt" | tail -1 | cut -c1-120)
    echo "$id $t rc=$rc  $last" | tee -a "$SUM"
  done
done < "$ROOT/_shared/scripts/store_all.list"
