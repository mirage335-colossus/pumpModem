#pragma once

#include "datapump/matrix/message.hpp"
#include "datapump/matrix/modem.hpp"

namespace datapump::matrix::detail {

inline void validate_message_train(const Profile& profile, std::span<const std::uint16_t> slots,
                                   unsigned quiet_slots, bool allow_private = false) {
    if (!profile.wide_eme_capture || !profile.eme_rolling_waveform() ||
        profile.utc_slot().count() % profile.utc_opening_period().count() != 0 ||
        (quiet_slots != 1 && quiet_slots != 2) || slots.empty() ||
        slots.size() > (allow_private ? private_train_limit : std::size_t{512}))
        throw Error("Matrix acquisition trains require a wide EME waveform and a bounded 1- or 2-slot quiet interval.");
    std::size_t data = 0;
    unsigned quiet = 0;
    for (const auto slot : slots) {
        if (slot == quiet_transmit_slot) {
            if (!data || ++quiet > quiet_slots) throw Error("Invalid scheduled Matrix quiet interval.");
            continue;
        }
        if (quiet) {
            if (quiet != quiet_slots) throw Error("Matrix acquisition train is missing a scheduled quiet slot.");
            data = 0;
            quiet = 0;
        }
        if (slot > quiet_transmit_slot || ++data > (allow_private ? private_word_limit : message_word_limit()))
            throw Error("Matrix acquisition train exceeds the bounded DATA episode size.");
    }
    if (quiet) throw Error("Matrix acquisition train must end in DATA.");
}

} // namespace datapump::matrix::detail
