#!/bin/bash
# Mix comb-filter scan over every built plugin that has a Mix control.
cd "$(dirname "$0")"; ROOT=../..; : > logs/mixscan.txt
while IFS='|' read -r id dir target product bundle; do
  vst="$ROOT/$dir/build-claims/${target}_artefacts/Release/VST3/$product.vst3"
  [ -d "$vst" ] || continue
  grep -q "^  Mix " "logs/params-$id.txt" 2>/dev/null || continue
  line=$(build/NovaClaims_artefacts/Release/NovaClaims --run "$id" "$vst" 2>/dev/null | grep "Mix 0%")
  printf "%-16s %s\n" "$id" "$line" >> logs/mixscan.txt
done < ../../_shared/scripts/store_all.list
echo done >> logs/mixscan.txt
