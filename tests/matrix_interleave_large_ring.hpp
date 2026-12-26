#pragma once

// Included in test_matrix_interleave.cpp alongside the end-to-end parity cases.
void check_large_ring() {
    // Four 256 s words produce a 128,000-row history. Six guarded windows
    // at this width exceed the shared Vulkan staging allowance.
    constexpr Profile p{.copies = 50, .waveform = Waveform::mid_15_62,
                        .coded_mfsk = true, .mfsk_looks = 10};
    constexpr unsigned windows = 6, positions = 32, trials = 4;
    constexpr unsigned stride = windows * (positions + 2);
    constexpr unsigned rows = p.mfsk_history_span() / p.mfsk_projection_step();
    static_assert(rows == 128000 && rows * stride * sizeof(float) > 64 * 1024 * 1024);
    std::uint16_t mask{};
    const auto code = make_mfsk_code(p, Crypto::amateur(), 17, mask);
    const auto maps = std::make_shared<detail::MapBankStamp>();
    std::string error;
    auto device = detail::make_device_scorer(error);
    if (!device) throw std::runtime_error(error);

    const auto score = [&](unsigned size, const auto& stamp) {
        std::vector<float> ring(size * stride);
        std::array<detail::MfskAddress, trials> addresses{};
        const auto first = size - trials * code.tones.size() / 2;
        const auto row = [&](unsigned trial, std::size_t i) {
            // Scramble visits across both sides of the ring wrap. Adjacent
            // starts with the same clock can reuse the dense index table.
            return (first + trials * ((73 * i) % code.tones.size()) + trial) % size;
        };
        for (unsigned t = 0; t < trials; ++t) {
            addresses[t] = {0, t / 2, first + t};
            for (std::size_t i = 0; i < code.tones.size(); ++i) {
                const auto& tone = code.tones[i];
                auto* powers = ring.data() + stride * row(t, i);
                for (unsigned w = 0; w < windows; ++w) {
                    const unsigned word = 173 + t * windows + w;
                    const auto bin = tone.position[code.labels[tone.symbol][word]];
                    powers[bin * windows + w] = 2.f + w;
                    powers[positions * windows + w] = 1.f;
                    powers[(positions + 1) * windows + w] = 1.f + t;
                }
            }
        }
        detail::MfskBatch batch{
            std::as_bytes(std::span(ring)), stamp, first + trials * code.tones.size(),
            positions, positions, windows, std::span(&code, 1), addresses,
            [&](std::size_t trial, std::span<std::uint32_t> out) {
                for (std::size_t i = 0; i < out.size(); ++i) out[i] = row(trial, i);
            }, maps};
        unsigned claimed = 0;
        const auto claim = [&](std::size_t capacity) {
            if (claimed == trials) return detail::HypothesisRange{};
            check(capacity >= 2, "Vulkan tile too small for two MFSK starts");
            claimed += 2;
            return detail::HypothesisRange{trials - claimed, 2};
        };
        detail::DeviceScore receipt;
        std::array<detail::MfskPeak, trials * windows> peaks{};
        if (!device->score_mfsk(batch, peaks, receipt, error, claim)) throw std::runtime_error(error);
        check(claimed == trials && receipt.result_bytes == sizeof(peaks),
              "Vulkan did not score all MFSK claims");
        const auto uploaded = size == rows ? trials * code.tones.size() : size;
        check(receipt.row_bytes == uploaded * stride * sizeof(float),
              "Wrong MFSK history upload or stale resident ring after tiling");
        for (unsigned i = 0; i < peaks.size(); ++i)
            check(peaks[i].word == 173 + i && peaks[i].score == (1 + i % windows) * code.tones.size() &&
                  peaks[i].variance == (1 + i / windows) * code.tones.size(),
                  "Vulkan MFSK claim lost a wrapped row, tone or window");
    };
    const auto resident = std::make_shared<detail::MfskHistoryStamp>();
    score(8192, resident);
    score(rows, std::make_shared<detail::MfskHistoryStamp>());
    score(8192, resident);
    std::cout << "Large ring parity on " << device->name() << " · 24 peaks per ring\n";
}
