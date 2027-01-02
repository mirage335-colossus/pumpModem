#!/bin/bash
set -u
site=$1
case $site in
 IN) url=http://kg9pn.3utilities.com:8073/metrics.json ;;
 NY) url=http://w2ndg.mynetgear.com:8073/metrics.json ;;
 WV) url=https://laurelnhardy.ddns.net:8073/metrics.json ;;
 *) exit 1;;
esac
for attempt in {1..13}; do
 if [[ $(date -u +%s) -gt $(date -u --date='2027-01-02T03:54:00Z' +%s) ]]; then break; fi
 users=$(curl -sS --max-time 5 "$url" | node -e "let a='';process.stdin.on('data',b=>a+=b);process.stdin.on('end',()=>{try{console.log(JSON.parse(a).openwebrx.users)}catch(e){console.log('unavailable')}})")
 echo "$(date -u +%s) $site users $users"
 if [[ "$users" == 0 ]]; then
   node capture.cjs "$site" "JO97-20270102-${site}${2:-}"
   break
 fi
 sleep 40
done
