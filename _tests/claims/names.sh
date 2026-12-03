#!/bin/bash
# names.sh id...  -> control names found in a plugin's source (and its _shared core)
cd "$(dirname "$0")/../.."
for id in "$@"; do
  dir=$(grep "^$id|" _shared/scripts/store_all.list | cut -d'|' -f2)
  core=$(grep -oE '_shared/Nova[A-Za-z0-9]+Core' "$dir/CMakeLists.txt" | head -1)
  echo "## $id"
  grep -rhE -A3 'AudioParameter(Float|Bool|Choice|Int)>?|ParameterID' "$dir/Source" $core --include=*.cpp --include=*.h 2>/dev/null \
    | grep -oE '"[A-Za-z][^"]{0,30}"' | awk '!s[$0]++' | paste -sd' ' - | cut -c1-600
done
