#!/bin/sh
# usage: run_profiles.sh <line_profile binary>   (from the repository root)
C=_ref/satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/captures
p() { "$bin" "$C/$1.$2@$C/$1-dial.tsv" "$3" "$4" "$5"; echo; }
bin=$1
p NMjo-01 adpcm 145870365 1798429676 1798429760   # JO-97 DATA interval
p NM-01   adpcm 145931450 1798430075 1798430250   # TO-108 section
p FW-01   s16   145872417 1798429676 1798429760
p FW-01   s16   145931900 1798430075 1798430250
