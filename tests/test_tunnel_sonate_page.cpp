#include "datapump/tunnel/sonate_page.hpp"
#include "tunnel_slow_page.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump;
using namespace datapump::tunnel;
using namespace datapump::tunnel::sonate;

namespace {
void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

template<class F>
void throws(F&& f, const char* why) {
    try { f(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error(why);
}

void calendar() {
    constexpr double first = 1798584738.;
    const auto at = slot_at(first);
    check(at.utc == first && at.pilot == 0 && at.position == 54,
          "field calendar no longer matches the recorded pass");
    const auto before = slot_at(first - 0.001);
    check(before.utc == first - spacing && before.pilot == slots - 1 &&
          before.position == 53, "calendar boundary did not keep the prior coordinate");
    const auto after = slot_at(first + spacing);
    check(after.utc == first + spacing && after.pilot == 1 && after.position == 55,
          "calendar boundary did not advance both public coordinates");
    check(slot_after(first + 0.1).utc == first + spacing &&
          slot_after(first + spacing).utc == first + spacing,
          "next-slot selection did not round forward at the boundary");
    const auto wrapped = slot_at(first + slots * spacing);
    check(wrapped.pilot == at.pilot && wrapped.position != at.position,
          "pilot identity did not wrap independently of FEC coordinate");
    throws([] { (void)slot_at(-1.); }, "negative time accepted");
    throws([] { (void)slot_after(std::numeric_limits<double>::infinity()); },
           "non-finite time accepted");
}

void map_and_shapes() {
    const std::array<std::pair<Bytes, unsigned>, 5> samples{{
        {Bytes{'a','b','3','p','i'}, 54},
        {Bytes{'a','b','3','p','i',' '}, 56},
        {Bytes{'H','E','L'}, 58},
        {Bytes{'a','b','3','p','j','/','p'}, 60},
        {Bytes(16, '!'), 72}
    }};
    for (const auto& [source, expected] : samples) {
        const auto layout = text_layout(source);
        std::size_t planned = layout.bytes;
        if (layout.nano()) planned = layout.bytes;
        else if (layout.micro()) planned = std::max<std::size_t>(3, layout.bytes);
        else if (layout.tiny()) planned = tiny_page_source_bytes;
        else if (layout.compact()) planned = std::max<std::size_t>(6, layout.bytes);
        else planned = std::max<std::size_t>(8, layout.bytes);
        check(required_positions(planned) == expected,
              "planned bytes selected the wrong fixed page class");

        const auto record = seal_page({}, "0", source, 1798544688);
        const auto code = encode(record, expected);
        check(code.size() == coordinates, "outer code has incorrect fixed length");
        if (expected == source_count) {
            for (unsigned i = 0; i < source_count; ++i)
                check(code[i] == slow_page::fragment(record, i, 8),
                      "the historical 54-position wire map changed");
        }

        Observations received;
        for (unsigned i = 0; i < coordinates; ++i) received.at[i] = code[i];
        const auto recovered = received.verify("0");
        check(recovered && recovered->bytes == source && recovered->utc == 1798544688 &&
              !recovered->authenticated && !recovered->file && !recovered->save_allowed(),
              "fixed-class page did not pass native page verification");
        check(!received.verify("1"), "page passed under another channel");
        check(!received.verify(""), "page passed with an invalid channel");

        // Sparse and permuted windows keep the local FEC coordinate. The
        // erased slots do not shift later observations.
        Observations sparse;
        for (unsigned i = 0; i < coordinates; ++i)
            if (i % 7 != 2) sparse.at[i] = code[i];
        check(sparse.verify("0").has_value(), "sparse fixed coordinates failed recovery");
        Observations parity_heavy;
        for (unsigned i = expected - 2; i < coordinates; ++i)
            parity_heavy.at[i] = code[i];
        check(parity_heavy.count() >= expected && parity_heavy.verify("0").has_value(),
              "late systematic and parity observations were not used for recovery");
    }
    check(required_positions(0) == 54 && required_positions(2) == 54 &&
          required_positions(3) == 56 && required_positions(4) == 56 &&
          required_positions(5) == 58 && required_positions(6) == 60 &&
          required_positions(7) == 60 && required_positions(8) == 72 &&
          required_positions(16) == 72, "page class boundaries changed");
    throws([] { (void)required_positions(17); }, "oversized page was admitted");
    throws([] { (void)encode(Record{}, 55); }, "unsupported page class was admitted");
}

void errors_and_mixing() {
    const Bytes text{'a','b','3','p','i'};
    const auto record = seal_page({}, "0", text, 1798544688);
    const auto code = encode(record);
    Observations corrected;
    for (unsigned i = 0; i < coordinates; ++i) corrected.at[i] = code[i];
    corrected.at[3] = std::uint8_t(*corrected.at[3] ^ 0x53);
    corrected.at[93] = std::uint8_t(*corrected.at[93] ^ 0x91);
    const auto result = corrected.verify("0");
    check(result && result->bytes == text, "bounded unknown errors defeated RS and integrity");

    const Bytes other{'d','a','t','a'};
    const auto other_record = seal_page({}, "0", other, 1798544689);
    const auto other_code = encode(other_record, 58);
    Observations mixed;
    for (unsigned i = 0; i < coordinates; ++i)
        mixed.at[i] = (i % 2) ? code[i] : other_code[i];
    check(!mixed.verify("0"), "different page symbols combined into delivery");

    Observations short_input;
    for (unsigned i = 0; i < source_count - 1; ++i) short_input.at[i] = code[i];
    check(!short_input.verify("0"), "53 observations verified the minimum page");
}
} // namespace

int main() try {
    calendar();
    map_and_shapes();
    errors_and_mixing();
    std::cout << "SONATE-2 fixed page and calendar checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
