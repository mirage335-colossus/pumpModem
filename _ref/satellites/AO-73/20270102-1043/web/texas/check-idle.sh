#!/bin/bash
set -u
cd "$(dirname "$0")"
cutoff=$(date --utc --date='2027-01-02T10:53:00Z' +%s)
for attempt in {1..13}; do
 (( $(date --utc +%s) < cutoff )) || exit 0
 users=$(curl --fail --silent --show-error --max-time 6 https://openweb.kwolf.us/metrics.json | node -e "let a='';process.stdin.on('data',b=>a+=b);process.stdin.on('end',()=>{try{console.log(JSON.parse(a).openwebrx.users)}catch(e){console.log('unavailable')}})")
 echo "$(date --utc +%s) Ntx users $users"
 if [[ "$users" == 0 ]]; then
   node capture.cjs Ntx AO73NTXidle
   exit $?
 fi
 sleep 40
done
