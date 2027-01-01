"""Illustrative geometric term only. Constant relay gain, constant antenna gains and noise."""
import csv, math, statistics as st
g=list(csv.DictReader(open('results/geometry.csv')))
with open('results/range-comparison.csv','w') as out:
 w=csv.writer(out);w.writerow(['CP_elevation_band','arc','mean_CP_bearing_deg','mean_CP_range_km','mean_Auto_PEP_W','mean_LV_elevation_deg','mean_LV_range_km','mean_NY_elevation_deg','mean_NY_range_km','LV_two_leg_geometric_change_vs_rising_dB','NY_two_leg_geometric_change_vs_rising_dB'])
 for h in [40,50]:
  for j in (0,1):
   b=[r for r in g if h<=float(r['CP_elevation_deg'])<h+10 and (int(r['epoch'])>1798767358)==j]
   a=[round(st.mean(float(r[k]) for r in b),2) for k in ['CP_azimuth_deg','CP_range_km','Auto_PEP_W','LV_el_deg','LV_range_km','NY_el_deg','NY_range_km']]
   level=[st.mean(float(r['Auto_PEP_W'])/(float(r[s+'_range_km'])*float(r['CP_range_km']))**2 for r in b) for s in ('LV','NY')]
   if j==0:rising=level
   w.writerow([str(h)+'–'+str(h+10),('Rising','Setting')[j]]+a+[round(10*math.log10(x/y),2) for x,y in zip(level,rising)])
