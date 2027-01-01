#pragma once

// A small, deterministic codebook made from repeated closed two-character
// cells. This is an offline transmission experiment. It is not used by the
// application transmitter.
#include "tunnel_inverse_design.hpp"

#include <array>
#include <complex>
#include <vector>

namespace datapump::tunnel::inverse_test {
namespace periodic_detail {

struct Candidate {
    Bytes text;
    std::vector<Z> signature;
    double energy{};
};

inline Word as_word(std::span<const Edge* const> path) {
    Word result;
    result.text.reserve(path.size());
    unsigned bit = 0;
    for (const auto* edge : path) {
        result.text.push_back(edge->letter);
        for (const auto state : edge->bits) result.tones[bit++] = state;
    }
    return result;
}

inline std::vector<Candidate> candidates(unsigned length) {
    if (length != 10 && length != 11) throw std::invalid_argument("periodic word length");
    std::vector<Word> paths;
    const auto& table = edges();
    for (const auto& first : table[0]) {
        for (const auto& second : table[first.next]) {
            if (second.next != 0 || (length == 10 && second.letter == ' ')) continue;
            std::vector<const Edge*> path;
            path.reserve(length);
            for (unsigned repeat = 0; repeat < 5; ++repeat) {
                path.push_back(&first);
                path.push_back(&second);
            }
            if (length == 11) {
                for (const auto& last : table[0]) {
                    if (last.next != 0 || (last.letter == ' ')) continue;
                    auto extended = path;
                    extended.push_back(&last);
                    paths.push_back(as_word(extended));
                }
            } else {
                paths.push_back(as_word(path));
            }
        }
    }
    if (paths.size() < 16) throw std::logic_error("too few closed periodic words");

    // Compare each public candidate through the same nominal continuous-phase
    // Bell model at both RF signs, two useful offsets, all sampled Bell phases,
    // and both entering NRZI states. The four frequencies form a compact
    // multi-line signature, not an independent-power detector.
    constexpr unsigned phase_count = 12;
    constexpr std::array<double, 4> frequencies{1200., -1200., 1700., -1700.};
    std::vector<Projection> model;
    model.reserve(2 * frequencies.size() * phase_count);
    for (unsigned sign = 0; sign < 2; ++sign)
        for (const auto frequency : frequencies)
            for (unsigned p = 0; p < phase_count; ++p)
                model.emplace_back(length, sign == 0, frequency, turn * p / phase_count);

    std::vector<Candidate> measured;
    measured.reserve(paths.size());
    for (const auto& word : paths) {
        Candidate candidate;
        candidate.text = word.text;
        candidate.signature.reserve(2 * frequencies.size() * phase_count);
        for (const auto& projection : model) {
            const auto value = projection.evaluate(word);
            candidate.signature.push_back(value);
            candidate.energy += std::norm(value);
        }
        measured.push_back(std::move(candidate));
    }
    return measured;
}

inline double distance(const Candidate& a, const Candidate& b) {
    double square = 0.;
    for (std::size_t i = 0; i < a.signature.size(); ++i)
        square += std::norm(a.signature[i] - b.signature[i]);
    return square / std::max(1e-30, a.energy + b.energy);
}

inline std::array<std::vector<Bytes>, 2> select() {
    std::array<std::vector<Bytes>, 2> result;
    for (unsigned length : {10u, 11u}) {
        auto pool = candidates(length);
        // Seed with the strongest all-line signature. Greedily add the word
        // with the largest worst-case normalized complex distance to the set.
        // This uses no page or noise realization and stays within the four
        // selected signed line coordinates.
        auto first = std::ranges::max_element(pool, {}, &Candidate::energy);
        std::vector<std::size_t> chosen{static_cast<std::size_t>(first - pool.begin())};
        while (chosen.size() < 16) {
            double best = -1.;
            std::size_t winner = pool.size();
            for (std::size_t i = 0; i < pool.size(); ++i) {
                if (std::ranges::find(chosen, i) != chosen.end()) continue;
                double nearest = std::numeric_limits<double>::infinity();
                for (const auto old : chosen) nearest = std::min(nearest, distance(pool[i], pool[old]));
                const double value = nearest * (0.5 + 0.5 * pool[i].energy / first->energy);
                if (value > best) { best = value; winner = i; }
            }
            if (winner == pool.size()) throw std::logic_error("periodic codebook selection stalled");
            chosen.push_back(winner);
        }
        auto& words = result[length - 10];
        words.reserve(16);
        for (unsigned i = 0; i < 16; ++i) words.push_back(pool[chosen[i]].text);
    }
    return result;
}

} // namespace periodic_detail

inline Book periodic_book() {
    static const auto selected = periodic_detail::select();
    Book book{{}, Objective::periodic, {}};
    for (unsigned i = 0; i < 16; ++i) {
        book.words[i] = selected[0][i];
        book.words[16 + i] = selected[1][i];
    }
    for (unsigned length : {10u, 11u})
        for (unsigned value = 0; value < 16; ++value) {
            const auto& word = book.word(length, value);
            const auto& table = edges();
            unsigned state = 0;
            for (const auto letter : word) {
                const auto it = std::ranges::find_if(table[state], [letter](const Edge& edge) {
                    return edge.letter == letter;
                });
                if (it == table[state].end()) throw std::logic_error("periodic word is not printable");
                state = it->next;
            }
            if (state != 0 || word.empty() || word.back() == ' ')
                throw std::logic_error("periodic word does not close at Mark");
        }
    return book;
}

} // namespace datapump::tunnel::inverse_test
