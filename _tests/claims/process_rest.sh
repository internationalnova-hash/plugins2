#!/bin/bash
# As each remaining plugin finishes building: claim checks + its own test suites.
cd "$(dirname "$0")"
done_list=" nova-chord nova-clean nova-sub nova-heat nova-master nova-translate nova-voice nova-one nova-apex nova-level nova-clip nova-curve nova-tone nova-silk nova-console nova-delay nova-aura nova-space nova-harmony nova-motion nova-vox nova-doubler nova-keys nova-aimaster "
while true; do
  for id in $(grep -oE "(built|FAILED) [a-z0-9-]+" logs/build_all.txt | awk '{print $2}'); do
    [[ "$done_list" == *" $id "* ]] && continue
    done_list="$done_list$id "
    SKIP_PLUGINVAL=1 ONLY="$id" ./run_all.sh >> logs/rest_summary.txt 2>&1
    ONLY="$id" ./suites_all.sh >> logs/rest_suites.txt 2>&1
  done
  grep -q "^done:" logs/build_all.txt && [ "$(grep -cE '(built|FAILED) ' logs/build_all.txt)" -le "$(echo $done_list | wc -w)" ] && break
  sleep 20
done
echo finished
