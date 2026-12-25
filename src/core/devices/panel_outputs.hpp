// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "core/scanner_io.hpp"

namespace emu {
// Left panel S-6153-001. /CLR is tied high, so startup levels are unknown.
struct PanelOutputs {
    std::optional<std::uint8_t> ic1;
    std::optional<std::uint8_t> ic2;
    std::optional<std::uint8_t> ic3;

    // One completed OUT represents the rising edge at strobe release.
    [[nodiscard]] bool write(ScannerIoSelection selected, std::uint8_t data) noexcept {
        if (selected.overlaps() || !selected.strobe) return false;
        switch (*selected.strobe) {
        case ScannerStrobe::wl0: ic1 = data; break;
        case ScannerStrobe::wl1: ic3 = data & 0x3f; break;
        case ScannerStrobe::wl2: ic2 = data & 0x3f; break;
        default: return false;
        }
        return true;
    }
};
}
