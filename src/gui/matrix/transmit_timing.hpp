#pragma once
#include "datapump/matrix/modem.hpp"
#include <chrono>
#include <iomanip>
#include <sstream>
#include <string>

namespace datapump::gui::matrix_ui {
inline std::string scheduled_data_start_text(matrix::UtcTime window_opens,matrix::UtcTime committed) {
    using namespace std::chrono;
    const auto utc=[](matrix::UtcTime when) {
        const auto date=floor<days>(when);
        const year_month_day day{date};
        const hh_mm_ss time{floor<milliseconds>(when-date)};
        std::ostringstream out;
        out<<std::setfill('0')<<std::setw(4)<<int(day.year())<<'-'<<std::setw(2)<<unsigned(day.month())
           <<'-'<<std::setw(2)<<unsigned(day.day())<<' '<<std::setw(2)<<time.hours().count()<<':'
           <<std::setw(2)<<time.minutes().count()<<':'<<std::setw(2)<<time.seconds().count()<<'.'
           <<std::setw(3)<<time.subseconds().count()<<" UTC";
        return out.str();
    };
    std::ostringstream out;
    out<<"Window opens "<<utc(window_opens)<<" · Audio DATA committed "<<utc(committed)
       <<" · delay "<<std::showpos<<std::fixed<<std::setprecision(3)
       <<duration<double>(committed-window_opens).count()<<" s";
    return out.str();
}
}
