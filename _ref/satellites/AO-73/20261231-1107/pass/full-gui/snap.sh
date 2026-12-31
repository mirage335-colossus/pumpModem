#!/bin/bash
export DISPLAY=:283
sleep 9
window=$(xwininfo -root -tree | awk '/"Data Pump"/ {print $1; exit}')
test -n "$window" || exit 1
for spec in 60:early 310:word 400:pending 474:approach; do
  sec=${spec%:*}; name=${spec#*:}
  while [[ ! -f echo.raw || $(stat -c%s echo.raw) -lt $((sec*96000)) ]]; do [[ -e /tmp/.X283-lock ]] || exit 1; sleep .15; done
  n=$(stat -c %s echo.raw)
  import -window "$window" "$name.png" || exit 1
  echo "$name $n $(date -u +%T)"; cmp -n "$n" echo.raw sent.s16 && echo prefix-equal
done
for name in boundary final after; do
 sleep 3
 import -window "$window" "$name.png"
 echo "$name $(stat -c%s echo.raw) $(date -u +%T)"
done
n=$(stat -c%s sent.s16)
cmp -n "$n" echo.raw sent.s16 && echo "$n bytes confirmed"
sha256sum sent.s16; head -c "$n" echo.raw | sha256sum
