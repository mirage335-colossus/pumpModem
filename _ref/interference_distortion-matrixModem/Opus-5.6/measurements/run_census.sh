#!/bin/sh
# usage: run_census.sh <line_census binary>   (from the repository root)
M=_ref/satellite/Astra-6.3/measurements
C=$M/cedar-park-matrix-20261228
R=$M/rs44-matrix-20261226
T=$M/to108-matrix-20261227
set --  "$1" \
 $C/captures/NMjo-01.adpcm@$C/captures/NMjo-01-dial.tsv \
 $C/captures/NM-01.adpcm@$C/captures/NM-01-dial.tsv \
 $C/captures/FW-01.s16@$C/captures/FW-01-dial.tsv \
 $C/captures/WV-01.adpcm@$C/captures/WV-01-dial.tsv \
 $C/captures/NMbeacon-01.adpcm@$C/captures/NMbeacon-01-dial.tsv \
 $C/captures/AR131-01.adpcm@$C/captures/AR131-01-dial.tsv \
 $C/captures/NY131-01.adpcm@$C/captures/NY131-01-dial.tsv \
 $C/captures/WV131-01.adpcm@$C/captures/WV131-01-dial.tsv \
 $R/NM-MATRIX-01.adpcm@$R/NM-MATRIX-01-dial.tsv \
 $R/NY-MATRIX-01.adpcm@$R/NY-MATRIX-01-dial.tsv \
 $R/WV-RS-01.adpcm@$R/WV-RS-01-dial.tsv \
 $R/WV-BEA-01.adpcm@$R/WV-BEA-01-dial.tsv \
 $T/FW-TO108-01.s16@$T/FW-TO108-01-dial.tsv \
 $T/NM-TO108-01.adpcm@$T/NM-TO108-01-dial.tsv \
 $C/station/jo-ear.pcm $C/station/to-ear.pcm $C/station/so-ear.pcm $C/station/so131-ear.pcm \
 $C/station/to-carriers.pcm $M/hf-ft8-20261222/*.f32
exec "$@"
