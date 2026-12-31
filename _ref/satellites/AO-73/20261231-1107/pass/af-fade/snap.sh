#!/bin/bash
export DISPLAY=:285
sleep 9
window=$(xwininfo -root -tree | awk '/"Data Pump"/ {print $1; exit}')
test -n "$window" || exit 1
for spec in 60:early 288:before 314:word 330:cut 346:resumed 361:later; do
  sec=${spec%:*}; name=${spec#*:}
  while [[ ! -f echo.raw || $(stat -c%s echo.raw) -lt $((sec*96000)) ]]; do [[ -e /tmp/.X285-lock ]] || exit 1; sleep .15; done
  n=$(stat -c %s echo.raw)
  import -window "$window" "$name.png" || exit 1
  echo "$name $n $(date -u +%T)"; cmp -n "$n" echo.raw sent.s16 && echo prefix-equal
done
for name in final after; do
 sleep 3
 import -window "$window" "$name.png"
 echo "$name $(stat -c%s echo.raw) $(date -u +%T)"
done
n=$(stat -c%s echo.raw)
cmp -n "$n" echo.raw sent.s16 && echo "$n bytes confirmed"
head -c "$n" sent.s16 | sha256sum; head -c "$n" echo.raw | sha256sum
