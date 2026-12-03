#!/bin/bash
# Rebuild the claims VST3 of the given store ids, 3 at a time; log to logs/rebuild.txt
cd "$(dirname "$0")"; ROOT=../..; : > logs/rebuild.txt
build_one () {
  IFS='|' read -r id dir target product bundle <<< "$(grep "^$1|" $ROOT/_shared/scripts/store_all.list)"
  if (cd "$ROOT/$dir" && cmake --build build-claims --target "${target}_VST3" -j 4 > "/tmp/rebuild-$id.log" 2>&1); then echo "built $id" >> logs/rebuild.txt; else echo "FAILED $id" >> logs/rebuild.txt; fi
}
export -f build_one; export ROOT
printf "%s\n" "$@" | xargs -P 3 -I{} bash -c 'build_one {}'
echo "done" >> logs/rebuild.txt
