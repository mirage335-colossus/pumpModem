#!/bin/bash
export DISPLAY=:279
sleep 9
window=$(xwininfo -root -tree | awk '/"Data Pump"/ {print $1; exit}')
test -n "$window" || exit 1
for spec in 60:early 310:word 400:pending 475:approach 480:boundary 484:past 487:final; do
  sec=${spec%:*}; name=${spec#*:}
  while [[ ! -f echo.raw || $(stat -c%s echo.raw) -lt $((sec*96000)) ]]; do [[ -e /tmp/.X279-lock ]] || exit 1; sleep .15; done
  n=$(stat -c %s echo.raw)
  import -window "$window" "$name.png" || exit 1
  echo "$name $n $(date -u +%T)"; cmp -n "$n" echo.raw sent.s16 && echo prefix-equal
done
sleep 2
import -window "$window" after.png
