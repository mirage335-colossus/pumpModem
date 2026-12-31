#!/bin/bash
set -eu
for site in FW NTX; do
  base="../ao73-live-20261231-1108/AO73$site-01"
  fmt=s16
  if [ "$site" = NTX ];then fmt=adpcm; fi
  origin=$(awk -v site="$site" '{n=site=="FW"?$2/2:2*(int($2/1009)*1001+($2%1009>8?$2%1009-8:0));printf "%.4f\n",$1/1000-n/48000}' "$base.tsv" | sort -n | awk 'NR==25{print $1}')
  echo "$site $origin"
  awk -v start="$origin" 'NR>1&&$1>start&&$1<1798715890{for(j=0;j<4;j++) {t=$1+j/4; f=11000-$5*145958000/299792.458;printf "%d %.2f 0 %g %g\n",int((t-start)*48000),t,f-1700,f+5900}}' "$site"39444.orbit.tsv | ../ao73-sonate-20261229/spectrum "$base.$fmt" 48000 > "$site.peaks.csv"
  awk -F'[\t,]' 'NR==FNR{if(NR>1)f[$1]=11000-$5*145958000/299792.458;next}FNR>1{printf "%.2f %.1f %.1f %.1f %d\n",$1,$4,$5,$5-f[int($1)],$NF}' "$site"39444.orbit.tsv "$site.peaks.csv" > "$site.offset"
  awk '{k=int(($1-1798715527)/15);n[k]++;p[k]+=$2;if($2>12)q[k]++;if($2>=16)r[k]++;if($2>max[k])max[k]=$2;clip+=$5}END{for(i=-5;i<24;i++)if(n[i]>0)printf "%+4ds %.1f dB mean, %.1f peak, >12dB %d/%d >16dB %d\n",i*15,p[i]/n[i],max[i],q[i],n[i],r[i];print "clip",clip}' "$site.offset"
  tail -12 "$site.offset"
done
