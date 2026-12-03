#!/bin/bash
# Claims-test builds: VST3 of every store plugin from current source, ALWAYS UNLOCKED (NOVA_TEST_UNLOCKED),
# in each plugin's build-claims folder. Test builds only; never sign or ship them.
# WORKERS parallel builders share the list through lock folders.
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
HERE="$ROOT/_tests/claims"; LOG="$HERE/logs"; LOCKS="$HERE/logs/locks"
mkdir -p "$LOG"; rm -rf "$LOCKS"; mkdir -p "$LOCKS"
WORKERS=${WORKERS:-3}; J=$(( $(sysctl -n hw.ncpu) / WORKERS + 1 ))
worker() {
  while IFS='|' read -r id dir target product bundle; do
    [ -z "$id" ] && continue
    [ -n "$ONLY" ] && [[ " $ONLY " != *" $id "* ]] && continue
    mkdir "$LOCKS/$id" 2>/dev/null || continue
    if cmake -S "$ROOT/$dir" -B "$ROOT/$dir/build-claims" -DCMAKE_BUILD_TYPE=Release -DNOVA_TEST_UNLOCKED=ON \
          -DFETCHCONTENT_SOURCE_DIR_JUCE="$HERE/juce-8.0.8" > "$LOG/build-$id.log" 2>&1 \
       && cmake --build "$ROOT/$dir/build-claims" --target "${target}_VST3" -j $J >> "$LOG/build-$id.log" 2>&1; then
       echo "built $id"
    else echo "FAILED $id (logs/build-$id.log)"; fi
  done < "$ROOT/_shared/scripts/store_all.list"
}
for w in $(seq $WORKERS); do worker & done; wait
echo "done: $(ls "$LOCKS" | wc -l | tr -d ' ') attempted"
