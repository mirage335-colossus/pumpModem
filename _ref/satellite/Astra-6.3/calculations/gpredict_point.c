/* Numerical comparison only. Build against the unmodified Gpredict 2.7
 * sgpsdp sources as described in ../tracking-comparison.md. The only
 * inputs are the fixed research fixtures from tracking_comparison.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sgp4sdp4.h"

int main(void)
{
    char lines[3][80] = {"Comparison"};
    sat_t sat = {0};
    geodetic_t site = {0};
    obs_set_t obs = {0};
    double jd, lat, lon;
    for (int i = 1; i <= 2; ++i) {
        if (!fgets(lines[i], sizeof lines[i], stdin)
            || strcspn(lines[i], "\r\n") != 69)
            return 1;
    }
    if (scanf("%lf %lf %lf", &jd, &lat, &lon) != 3
        || Get_Next_Tle_Set(lines, &sat.tle) != 1)
        return 2;
    const double minutes = (jd - Julian_Date_of_Epoch(sat.tle.epoch)) * 1440.0;
    select_ephemeris(&sat);
    const int deep = (sat.flags & DEEP_SPACE_EPHEM_FLAG) != 0;
    if (deep)
        SDP4(&sat, minutes);
    else
        SGP4(&sat, minutes);
    Convert_Sat_State(&sat.pos, &sat.vel);
    site.lat = Radians(lat);
    site.lon = Radians(lon);
    site.alt = 0.0;
    Calculate_Obs(jd, &sat.pos, &sat.vel, &site, &obs);
    printf("%d %d %.12f %.12f %.12f %.12f %.12f %.12f %.12f\n",
           sat.tle.catnr, deep, sat.pos.x, sat.pos.y, sat.pos.z,
           Degrees(obs.az), Degrees(obs.el), obs.range, obs.range_rate);
    return 0;
}
