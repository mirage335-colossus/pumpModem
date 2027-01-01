#!/bin/bash
set -eu
cd local-evidence/rs44-20270101/station
readlink /proc/2551181/exe >identity.txt
sha256sum /proc/2551181/exe >>identity.txt
date -u >>identity.txt
start=1798767106
end=1798767655
while [ "$(date +%s)" -le "$end" ]; do
    now=$(date +%s)
    if [ "$now" -lt "$((start-55))" ]; then sleep 10; continue; fi
    [ "$(xprop -id 0x2400005 _NET_WM_PID 2>/dev/null)" = '_NET_WM_PID(CARDINAL) = 2551181' ] || break
    if [ "$(xprop -id 0x2400005 WM_NAME 2>/dev/null)" != 'WM_NAME(STRING) = "Data Pump"' ]; then break; fi
    printf '%s\t' "$(date -u +%s.%N)" >>alsa.tsv
    awk 'NR==1 || /^owner_pid/ || /^hw_ptr/ || /^appl_ptr/{printf "%s ",$0}' /proc/asound/CODEC/pcm0p/sub0/status >>alsa.tsv
    amixer -c CODEC sget PCM | awk '/Front Left: Playback/{print $4,$6,$7}' >>alsa.tsv
    if [ "$now" -ge "${snap:-0}" ]; then
        import -window 0x2400005 "$(date -u +%H%M%S).png" || break
        if [ "$now" -lt "$((start+20))" ] || [ "$now" -gt "$((start+478))" ]; then snap=$((now+5)); else snap=$((now+25)); fi
    fi
    if [ "$now" -le "$((start+18))" ] || [ "$now" -gt "$((start+480))" ]; then sleep .7; else sleep 3; fi
done
