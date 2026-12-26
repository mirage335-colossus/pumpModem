#include "datapump/satellite/orbit.hpp"
#include "SGP4.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace datapump::satellite {
namespace {
constexpr double pi = 3.1415926535897932384626433832795;
constexpr double rad = pi / 180.0;
constexpr double seconds_day = 86400.0;
constexpr double earth_a = 6378.137;
constexpr double earth_e2 = 6.6943799901413165e-3;
constexpr double earth_omega = 7.29211514670698e-5;

[[noreturn]] void invalid() { throw std::invalid_argument("Invalid or unsupported satellite TLE"); }

int digit(char c) {
    if (c < '0' || c > '9') invalid();
    return c - '0';
}

char checksum(std::string_view line) {
    if(line.size()!=68)invalid();
    int sum = 0;
    for (std::size_t i = 0; i < 68; ++i) {
        char c = line[i];
        if (c >= '0' && c <= '9') sum += c - '0';
        else if (c == '-') ++sum;
        else if (!(c == ' ' || c == '+' || c == '.' || (c >= 'A' && c <= 'Z'))) invalid();
    }
    return static_cast<char>('0'+sum%10);
}

std::string_view checked_line(std::string_view line, char number) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' '))
        line.remove_suffix(1);
    if (line.size() != 69 || line[0] != number || line[1] != ' ') invalid();
    if (checksum(line.substr(0,68))!=line[68]) invalid();
    return line;
}

int unsigned_field(std::string_view s) {
    if (s.empty()) invalid();
    int n = 0;
    for (char c : s) n = 10 * n + digit(c);
    return n;
}

int catalog_id(std::string_view s) {
    if (s.size() != 5) invalid();
    if (s[0] >= '0' && s[0] <= '9') return unsigned_field(s);
    constexpr std::string_view alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ";
    auto n = alphabet.find(s[0]);
    if (n == std::string_view::npos) invalid();
    return static_cast<int>(n + 10) * 10000 + unsigned_field(s.substr(1));
}

double decimal(std::string_view s) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    if (s.empty()) invalid();
    if (s.front() == '+') s.remove_prefix(1);
    double n = 0;
    auto result = std::from_chars(s.data(), s.data() + s.size(), n, std::chars_format::fixed);
    if (result.ec != std::errc{} || result.ptr != s.data() + s.size() || !std::isfinite(n)) invalid();
    return n;
}

double compact(std::string_view s) {
    if (s.size() != 8) invalid();
    if (s == "        ") return 0;
    if (s[0] != ' ' && s[0] != '+' && s[0] != '-') invalid();
    // Some Gpredict files use a blank for a positive exponent sign. The
    // published TLE format specifies a sign, so accept this as a compatibility
    // extension while keeping the exponent digit mandatory.
    if (s[6] != '+' && s[6] != '-' && s[6] != ' ') invalid();
    double mantissa = unsigned_field(s.substr(1, 5)) / 100000.0;
    int exponent = digit(s[7]) * (s[6] == '-' ? -1 : 1);
    return (s[0] == '-' ? -mantissa : mantissa) * std::pow(10.0, exponent);
}

double epoch(std::string_view s) {
    if (s.size() != 14 || s[5] != '.') invalid();
    int yy = unsigned_field(s.substr(0, 2));
    int y = yy >= 57 ? yy + 1900 : yy + 2000;
    int doy = unsigned_field(s.substr(2, 3));
    int fraction = unsigned_field(s.substr(6, 8));
    using namespace std::chrono;
    auto jan1 = sys_days{year{y}/January/1};
    auto next = sys_days{year{y + 1}/January/1};
    if (doy < 1 || doy > (next - jan1).count()) invalid();
    return static_cast<double>(jan1.time_since_epoch().count() + doy - 1) * seconds_day
         + fraction * (seconds_day / 100000000.0);
}

std::string fixed_number(double value, int precision, std::size_t width) {
    if (!std::isfinite(value)) invalid();
    std::array<char, 64> buffer{};
    auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                std::chars_format::fixed, precision);
    if (result.ec != std::errc{}) invalid();
    std::string out(buffer.data(), result.ptr);
    if (out.size() > width) invalid();
    out.insert(out.begin(), width - out.size(), ' ');
    return out;
}

std::string digits(unsigned value, std::size_t width) {
    auto text=std::to_string(value);
    if(text.size()>width)invalid();
    return std::string(width-text.size(),'0')+text;
}

std::string catalog_field(int number) {
    if (number<1||number>339999) invalid();
    if (number<=99999) return digits(static_cast<unsigned>(number),5);
    constexpr std::string_view alphabet="ABCDEFGHJKLMNPQRSTUVWXYZ";
    const int block=number/10000-10;
    if (block<0||block>=static_cast<int>(alphabet.size())) invalid();
    return std::string(1,alphabet[static_cast<std::size_t>(block)])+
        digits(static_cast<unsigned>(number%10000),4);
}

std::string compact_field(double value) {
    if (!std::isfinite(value)) invalid();
    if (value==0) return " 00000-0";
    const bool negative=value<0;
    double magnitude=std::abs(value);
    int exponent=static_cast<int>(std::floor(std::log10(magnitude)))+1;
    exponent=std::max(-9,exponent);
    if(exponent > 9) invalid();
    long long mantissa=std::llround(std::pow(10.0,5-exponent)*magnitude);
    if (!mantissa) return " 00000-0";
    if (mantissa>=100000) {mantissa=10000; ++exponent;}
    if (mantissa<0||mantissa>99999||exponent < -9||exponent > 9) invalid();
    std::string result(1,negative?'-':' ');
    result+=digits(static_cast<unsigned>(mantissa),5);
    result+=exponent<0?'-':'+';
    result+=static_cast<char>('0'+std::abs(exponent));
    return result;
}

std::string ndot_field(double value) {
    if (!std::isfinite(value)||std::abs(value)>1.0) invalid();
    std::array<char,64> buffer{};
    auto written=std::to_chars(buffer.data(),buffer.data()+buffer.size(),std::abs(value),
                               std::chars_format::fixed,8);
    if (written.ec!=std::errc{}) invalid();
    std::string magnitude(buffer.data(),written.ptr);
    if (magnitude.size()<2||magnitude.front()!='0') invalid();
    magnitude.erase(magnitude.begin());
    return std::string(1,value<0?'-':' ')+magnitude;
}

std::string epoch_field(double utc) {
    using namespace std::chrono;
    // from_mean_elements bounds UTC to 1900–2200. Round to the nearest
    // 864 us within that day, carrying into the next day before encoding YY.
    const auto seconds=static_cast<long long>(std::floor(utc));
    auto day=floor<days>(sys_seconds{std::chrono::seconds{seconds}});
    const auto within=utc-duration_cast<std::chrono::seconds>(day.time_since_epoch()).count();
    auto ticks=std::llround(within*100000000./seconds_day);
    if(ticks==100000000) {day+=days{1};ticks=0;}
    const auto year=year_month_day{day}.year();
    if(int(year)<1957||int(year)>2056)invalid();
    const auto ordinal=(day-sys_days{year/January/1}).count()+1;
    return digits(int(year)%100,2)+digits(ordinal,3)+"."+digits(ticks,8);
}

std::string angle_field(double degrees) {
    // The mean elements are already canonical. Don't round up to 360.
    const auto units=std::llround(degrees*10000.)%3600000;
    return fixed_number(units/10000.,4,8);
}

struct Vec {
    double x, y, z;
};
Vec operator-(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
double dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
double norm(Vec a) { return std::sqrt(dot(a,a)); }

double sidereal(double unix_time) {
    // Vallado GMST 1982, approximating UT1 by UTC and polar motion by zero.
    double t = (unix_time - 946728000.0) / (36525.0 * seconds_day);
    double seconds = 67310.54841 + (876600.0*3600.0 + 8640184.812866)*t
                   + 0.093104*t*t - 6.2e-6*t*t*t;
    return std::remainder(seconds * (2*pi / seconds_day), 2*pi);
}
Vec rotate_to_fixed(Vec p, double angle) {
    double c = std::cos(angle), s = std::sin(angle);
    return {c*p.x + s*p.y, -s*p.x + c*p.y, p.z};
}
Vec geodetic_site(Site site) {
    double lat = site.latitude_deg * rad, lon = site.longitude_deg * rad;
    double h = site.altitude_m / 1000.0;
    double s = std::sin(lat), c = std::cos(lat);
    double n = earth_a / std::sqrt(1 - earth_e2*s*s);
    return {(n+h)*c*std::cos(lon), (n+h)*c*std::sin(lon), (n*(1-earth_e2)+h)*s};
}
std::array<double,3> subpoint(Vec p) {
    double horizontal = std::hypot(p.x, p.y);
    double lon = horizontal < 1e-12 ? 0 : std::atan2(p.y, p.x);
    if (horizontal < 1e-8)
        return {std::copysign(90.0, p.z), lon/rad, std::abs(p.z) - earth_a*std::sqrt(1-earth_e2)};
    double lat = std::atan2(p.z, horizontal * (1-earth_e2));
    for (int i = 0; i < 12; ++i) {
        double s = std::sin(lat);
        double n = earth_a / std::sqrt(1-earth_e2*s*s);
        double updated = std::atan2(p.z + earth_e2*n*s, horizontal);
        if (std::abs(updated-lat) < 1e-14) { lat = updated; break; }
        lat = updated;
    }
    double s = std::sin(lat), c = std::cos(lat);
    // Project onto the ellipsoid normal, avoiding division near the poles.
    double h = horizontal*c + p.z*s - earth_a*std::sqrt(1-earth_e2*s*s);
    return {lat/rad, lon/rad, h};
}
} // namespace

struct Orbit::Impl {
    elsetrec record{};
    int id;
    double epoch,half_ndot;
    MeanElements mean;
    GeneralPerturbations full;
    bool numeric_gp=false, receive_only=false;
    // Present only for an orbit parsed from a catalog TLE. Fit trials avoid
    // allocating or carrying source-record strings.
    std::shared_ptr<const Elements> source_tle;

    Impl(int number, const std::string& label, double when, double inc, double node,
         double ecc, double arg, double anomaly, double motion, double bstar, double ndot, double nddot)
        : id(number), epoch(when), half_ndot(ndot),mean{inc,node,ecc,arg,anomaly,motion},
          full{number,when,inc,node,ecc,arg,anomaly,motion,bstar,ndot,nddot} {
        if (!(inc >= 0 && inc <= 180 && node >= 0 && node < 360 && arg >= 0 && arg < 360 &&
              anomaly >= 0 && anomaly < 360 && ecc >= 0 && ecc < 1 && motion > 0 && motion <= 20 &&
              std::abs(bstar) <= 100)) invalid();
        constexpr double xpdotp = 1440.0 / (2*pi);
        const bool ok = SGP4Funcs::sgp4init(wgs72, 'i', label.c_str(), when/seconds_day + 7306.0,
            bstar, ndot/(xpdotp*1440.0), nddot/(xpdotp*1440.0*1440.0),
            ecc, arg*rad, inc*rad, anomaly*rad, motion/xpdotp, node*rad, record);
        if (!ok || record.error || !std::isfinite(record.no_unkozai) || record.no_unkozai <= 0) invalid();
    }
};

Orbit::Orbit(std::shared_ptr<const Impl> impl) : impl_(std::move(impl)) {}

Orbit::Orbit(std::string_view line1, std::string_view line2) {
    auto a = checked_line(line1, '1'), b = checked_line(line2, '2');
    // Fixed-column separators are validated independently of the checksum.
    for (auto n : {8, 17, 32, 43, 52, 61, 63})
        if (a[n] != ' ') invalid();
    for (auto n : {7, 16, 25, 33, 42, 51})
        if (b[n] != ' ') invalid();
    if (a[7] != 'U' && a[7] != 'C' && a[7] != 'S') invalid();
    if (a[62] != '0' && a[62] != ' ') invalid(); // Only ordinary SGP4.
    int id = catalog_id(a.substr(2,5));
    if (id <= 0 || id != catalog_id(b.substr(2,5))) invalid();
    double when = epoch(a.substr(18,14));
    double ndot = decimal(a.substr(33,10));
    double nddot = compact(a.substr(44,8));
    double bstar = compact(a.substr(53,8));
    double inc = decimal(b.substr(8,8));
    double node = decimal(b.substr(17,8));
    double ecc = unsigned_field(b.substr(26,7)) * 1e-7;
    double arg = decimal(b.substr(34,8));
    double anomaly = decimal(b.substr(43,8));
    double motion = decimal(b.substr(52,11));
    auto impl = std::make_shared<Impl>(id, std::string(a.substr(2,5)), when, inc, node, ecc,
                                      arg, anomaly, motion, bstar, ndot, nddot);
    impl->source_tle = std::make_shared<const Elements>(Elements{std::string(a),std::string(b),{}});
    impl_ = std::move(impl);
}

Orbit::Orbit(const GeneralPerturbations& gp) {
    if (gp.norad<1||gp.norad>339999||!std::isfinite(gp.epoch_utc)||
        gp.epoch_utc < -2208988800.0||gp.epoch_utc>7258118400.0||
        !(std::abs(gp.half_ndot)<1)||!(std::abs(gp.sixth_nddot)<1.e9)||
        !(gp.revs_per_day>=1.e-8)) invalid();
    auto impl=std::make_shared<Impl>(gp.norad,catalog_field(gp.norad),gp.epoch_utc,
        gp.inclination_deg,gp.node_deg,gp.eccentricity,gp.perigee_deg,
        gp.mean_anomaly_deg,gp.revs_per_day,gp.bstar,gp.half_ndot,gp.sixth_nddot);
    impl->numeric_gp=true;
    impl_=std::move(impl);
}

Orbit::Orbit(const Elements& elements) {
    if (elements.precise) {
        Orbit exact(*elements.precise);
        const auto rounded=exact.tle(exact.norad());
        // Compare dynamical fields at the actual TLE resolution, including
        // angular wrap through zero and the exponent-dependent drag step.
        if (Orbit(elements.line1,elements.line2).gp()!=Orbit(rounded.line1,rounded.line2).gp())
            invalid();
        auto copy=std::make_shared<Impl>(*exact.impl_);
        copy->source_tle=std::make_shared<const Elements>(Elements{elements.line1,elements.line2,{}});
        impl_=std::move(copy);
    } else {
        *this=Orbit(elements.line1,elements.line2);
    }
}

Orbit Orbit::from_mean_elements(int norad, double when, double inc, double node,
                                double ecc, double arg, double anomaly, double motion) {
    // The old public constructor is intentionally limited to five-digit
    // temporary IDs. Alpha-5 identity is admitted only by the explicit
    // observed-element APIs that preserve the spacecraft's real catalog ID.
    if (norad <= 0 || norad > 99999) invalid();
    return from_observed_elements(norad,when,{inc,node,ecc,arg,anomaly,motion},0.);
}

Orbit Orbit::from_observed_elements(int norad, double when, MeanElements m, double bstar, const Orbit* fixed_drag) {
    const bool inherited = fixed_drag && fixed_drag->norad()==norad && !fixed_drag->receive_only() &&
        fixed_drag->gp().bstar==bstar && bstar>0. && bstar<=.001;
    // Numeric labels here do not imply that any element set was loaded.
    if (norad <= 0 || norad > 339999 || !std::isfinite(when) ||
        when < -2208988800.0 || when > 7258118400.0 ||
        (!inherited && !(bstar>=0. && bstar<=max_observed_bstar))) invalid();
    auto impl=std::make_shared<Impl>(norad,catalog_field(norad),when,
        m.inclination_deg, m.node_deg, m.eccentricity, m.perigee_deg,
        m.mean_anomaly_deg, m.revs_per_day, bstar, 0., 0.);
    return Orbit(std::move(impl));
}

Orbit Orbit::from_published_drag(const Orbit& publication,double when,MeanElements m,double bstar) {
    const double reference=publication.gp().bstar;
    // Never ratchet the interval by using a previous fit as a new center.
    if(!publication.published()||!(reference>max_observed_bstar&&reference<=.001)||
       !(bstar>max_observed_bstar&&bstar<=.001&&std::abs(bstar-reference)<=.4*reference)||
       !(when>=-2208988800.&&when<=7258118400.))invalid();
    const auto id=publication.norad();
    return Orbit(std::make_shared<Impl>(id,catalog_field(id),when,m.inclination_deg,
        m.node_deg,m.eccentricity,m.perigee_deg,m.mean_anomaly_deg,m.revs_per_day,bstar,0.,0.));
}

Orbit Orbit::receive_curve(int norad,double when,MeanElements m,double bstar) {
    if(norad<=0||norad>339999||!(when>=-2208988800.&&when<=7258118400.)||
       !(std::abs(bstar)<=max_receive_bstar))invalid();
    auto impl=std::make_shared<Impl>(norad,catalog_field(norad),when,m.inclination_deg,
        m.node_deg,m.eccentricity,m.perigee_deg,m.mean_anomaly_deg,m.revs_per_day,bstar,0.,0.);
    impl->receive_only=true;
    return Orbit(std::move(impl));
}

bool Orbit::receive_only() const {return impl_->receive_only;}

double Orbit::sidereal_rad(double unix_utc) {
    if (!std::isfinite(unix_utc) || std::abs(unix_utc) > 1.e11)
        throw std::invalid_argument("Invalid UTC for sidereal angle");
    return sidereal(unix_utc);
}

int Orbit::norad() const { return impl_->id; }
double Orbit::epoch_utc() const { return impl_->epoch; }
double Orbit::tle_half_ndot() const { return impl_->half_ndot; }
double Orbit::period_seconds() const { return 2*pi*60 / impl_->record.no_unkozai; }
MeanElements Orbit::mean_elements() const { return impl_->mean; }
std::optional<MeanElements> Orbit::mean_elements_at(double utc) const {
    if (!std::isfinite(utc) || utc < -2208988800. || utc > 7258118400. ||
        std::abs(utc - impl_->epoch) > 36525. * seconds_day || impl_->record.method != 'n')
        return {};
    auto rec = impl_->record;
    double r[3], v[3];
    if (!SGP4Funcs::sgp4(rec, (utc - impl_->epoch) / 60., r, v) || rec.error ||
        !(rec.nm > 0) || !std::isfinite(rec.nm)) return {};
    const auto angle = [](double x) {
        return std::fmod(std::fmod(x/rad, 360.) + 360., 360.);
    };
    // SGP4 reports un-Kozai mean motion. Invert the same initializer used
    // by Orbit rather than treating that internal rate as a GP input.
    GeneralPerturbations seed{norad(),utc,rec.im/rad,angle(rec.Om),rec.em,
        angle(rec.om),angle(rec.mm),rec.nm*1440./(2*pi)};
    try {
        for (int i=0; i<3; ++i)
            seed.revs_per_day *= rec.nm * Orbit(seed).period_seconds() / (2*pi*60.);
        if (!(seed.revs_per_day > 0 && seed.revs_per_day <= 20.)) return {};
        return MeanElements{seed.inclination_deg,seed.node_deg,seed.eccentricity,
            seed.perigee_deg,seed.mean_anomaly_deg,seed.revs_per_day};
    } catch (const std::invalid_argument&) { return {}; }
}
GeneralPerturbations Orbit::gp() const { return impl_->full; }
bool Orbit::published() const {return impl_->source_tle||impl_->numeric_gp;}

Elements Orbit::tle(int number) const {
    if(receive_only())invalid();
    if (impl_->source_tle) {
        if (number != impl_->id) invalid();
        return *impl_->source_tle;
    }
    if (!impl_->numeric_gp && (number>99999 || impl_->id>99999) && number!=impl_->id) invalid();

    const auto& m = impl_->mean;
    const auto id=catalog_field(number);
    std::string line1="1 "+id+"U          "+epoch_field(impl_->epoch)
                    +" "+ndot_field(impl_->full.half_ndot)
                    +" "+compact_field(impl_->full.sixth_nddot)
                    +" "+compact_field(impl_->full.bstar)+" 0    1";
    const auto motion=fixed_number(m.revs_per_day,8,11);
    if(decimal(motion)<=0)invalid();
    std::string line2="2 "+id+" "+angle_field(m.inclination_deg)+" "+angle_field(m.node_deg)
                    +" "+digits(std::llround(m.eccentricity*1e7),7)+" "+angle_field(m.perigee_deg)
                    +" "+angle_field(m.mean_anomaly_deg)+" "+motion+"    0";
    line1+=checksum(line1);
    line2+=checksum(line2);
    return {std::move(line1),std::move(line2)};
}

std::optional<Position> Orbit::at(double unix_time, Site site) const {
    if (!std::isfinite(unix_time) || !std::isfinite(site.latitude_deg) ||
        !std::isfinite(site.longitude_deg) || !std::isfinite(site.altitude_m) ||
        std::abs(site.latitude_deg) > 90 || std::abs(site.longitude_deg) > 180 ||
        std::abs(site.altitude_m) > 1e7) return std::nullopt;
    double minutes = (unix_time - impl_->epoch) / 60.0;
    // Bound work on corrupt timestamps, especially for deep-space resonance.
    if (std::abs(minutes) > 36525.0*1440.0) return std::nullopt;
    auto rec = impl_->record;
    double r[3], v[3];
    if (!SGP4Funcs::sgp4(rec, minutes, r, v) || rec.error) return std::nullopt;
    double theta = sidereal(unix_time);
    Vec p = rotate_to_fixed({r[0],r[1],r[2]}, theta);
    Vec vi = rotate_to_fixed({v[0],v[1],v[2]}, theta);
    Vec velocity{vi.x + earth_omega*p.y, vi.y - earth_omega*p.x, vi.z};
    Vec relative = p - geodetic_site(site);
    double range = norm(relative);
    if (!std::isfinite(range) || range < 1e-9) return std::nullopt;
    double lat = site.latitude_deg*rad, lon = site.longitude_deg*rad;
    double east = -relative.x*std::sin(lon) + relative.y*std::cos(lon);
    double north = -relative.x*std::sin(lat)*std::cos(lon)
                 - relative.y*std::sin(lat)*std::sin(lon) + relative.z*std::cos(lat);
    double up = relative.x*std::cos(lat)*std::cos(lon)
              + relative.y*std::cos(lat)*std::sin(lon) + relative.z*std::sin(lat);
    double az = std::atan2(east,north)/rad;
    if (az < 0) az += 360;
    auto ground = subpoint(p);
    double rate = dot(relative,velocity)/range;
    double el = std::atan2(up,std::hypot(east,north))/rad;
    if (!std::isfinite(rate) || !std::isfinite(el) || !std::isfinite(ground[0]) ||
        !std::isfinite(ground[1]) || !std::isfinite(ground[2])) return std::nullopt;
    const double vertical=velocity.x*std::cos(lat)*std::cos(lon)
                         +velocity.y*std::cos(lat)*std::sin(lon)+velocity.z*std::sin(lat);
    return Position{ground[0],ground[1],ground[2],az,el,range,rate,norm(velocity),vertical};
}
} // namespace datapump::satellite
