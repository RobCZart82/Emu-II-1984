// SPDX-License-Identifier: AGPL-3.0-only
#include "core/devices/pio_programming.hpp"
#include <catch2/catch_test_macros.hpp>
#include <stdexcept>

TEST_CASE("PIO vectors are independent and survive hardware reset") {
    emu::PioProgramming pio;
    using Result = emu::PioProgramming::Result;
    REQUIRE_FALSE(pio.port(0).vector.has_value());
    REQUIRE_FALSE(pio.port(1).vector.has_value());
    REQUIRE(pio.write_control(0, 0xf8) == Result::accepted);
    REQUIRE(pio.write_control(1, 0xfa) == Result::accepted);
    REQUIRE(pio.port(0).vector == 0xf8);
    REQUIRE(pio.port(1).vector == 0xfa);
    REQUIRE(pio.write_control(0, 0x97) == Result::requires_interrupts);
    pio.reset();
    REQUIRE(pio.port(0).vector == 0xf8);
    REQUIRE(pio.port(1).vector == 0xfa);
    for (unsigned index = 0; index < 2; ++index) {
        REQUIRE(pio.port(index).interrupt_control == 0);
        REQUIRE(pio.port(index).mask == 0xff);
        REQUIRE_FALSE(pio.port(index).expects_mask);
    }
    REQUIRE(pio.write_control(0, 0xe2) == Result::accepted);
    REQUIRE(pio.port(0).vector == 0xe2);
    REQUIRE_THROWS_AS(pio.write_control(2, 0), std::out_of_range);
    REQUIRE_THROWS_AS(pio.port(2), std::out_of_range);
}

TEST_CASE("PIO pending masks take precedence over all command encodings") {
    using Result = emu::PioProgramming::Result;
    // Even vector, mode command, interrupt command and enable command shapes.
    for (const auto mask : {0, 0xf8, 0xcf, 0x87, 0x83, 0xff}) {
        emu::PioProgramming pio;
        REQUIRE(pio.write_control(0, 0xe0) == Result::accepted);
        REQUIRE(pio.write_control(0, 0x77) == Result::accepted);
        REQUIRE(pio.port(0).expects_mask);
        REQUIRE(pio.write_control(1, 0xfa) == Result::accepted);
        REQUIRE(pio.port(0).expects_mask);
        REQUIRE(pio.write_control(0, static_cast<std::uint8_t>(mask)) == Result::accepted);
        REQUIRE(pio.port(0).mask == mask);
        REQUIRE_FALSE(pio.port(0).expects_mask);
        REQUIRE(pio.port(0).vector == 0xe0);
        REQUIRE(pio.port(1).vector == 0xfa);
        REQUIRE(pio.port(1).mask == 0xff);
        REQUIRE(pio.write_control(0, 0xe2) == Result::accepted);
        REQUIRE(pio.port(0).vector == 0xe2);
    }
}

TEST_CASE("PIO interrupt enable changes preserve control conditions") {
    emu::PioProgramming pio;
    using Result = emu::PioProgramming::Result;
    REQUIRE(pio.write_control(0, 0x67) == Result::accepted);
    REQUIRE_FALSE(pio.port(0).expects_mask);
    REQUIRE(pio.write_control(0, 0x83) == Result::requires_interrupts);
    REQUIRE(pio.port(0).interrupt_control == 0xe7);
    // Bits 6-4 are ignored by an enable-only command.
    REQUIRE(pio.write_control(0, 0x73) == Result::accepted);
    REQUIRE(pio.port(0).interrupt_control == 0x67);
    REQUIRE(pio.write_control(1, 0x97) == Result::requires_interrupts);
    REQUIRE(pio.port(1).expects_mask);
    // The frontend reports the boundary even before the requested mask arrives.
    REQUIRE(pio.write_control(1, 0xff) == Result::requires_interrupts);
    REQUIRE_FALSE(pio.port(1).expects_mask);
}

TEST_CASE("PIO modes and unknown controls cannot silently continue a trace") {
    using Result = emu::PioProgramming::Result;
    for (unsigned index = 0; index < 2; ++index) {
        for (const auto mode : {0x0f, 0x4f, 0x8f, 0xcf, 0xff}) {
            emu::PioProgramming pio;
            const auto expected = index == 1 && mode == 0x8f
                ? Result::unsupported_control : Result::requires_io;
            REQUIRE(pio.write_control(index, static_cast<std::uint8_t>(mode)) == expected);
            REQUIRE_FALSE(pio.port(index).expects_mask);
        }
        for (const auto control : {0x01, 0x05, 0x09, 0x0b, 0x0d}) {
            emu::PioProgramming pio;
            REQUIRE(pio.write_control(index, static_cast<std::uint8_t>(control)) == Result::unsupported_control);
            REQUIRE_FALSE(pio.port(index).vector.has_value());
            REQUIRE(pio.port(index).interrupt_control == 0);
        }
    }
}

TEST_CASE("PIO bit-control direction bytes take precedence over commands") {
    using Result = emu::PioProgramming::Result;
    for (const auto value : {0, 0xf8, 0xcf, 0x87, 0x83, 0xff}) {
        emu::PioProgramming pio;
        REQUIRE(pio.write_control(0, 0xe0) == Result::accepted);
        REQUIRE(pio.write_control(0, 0xcf) == Result::requires_io);
        REQUIRE(pio.port(0).mode == 3);
        REQUIRE(pio.port(0).expects_direction);
        REQUIRE(pio.write_control(1, 0xfa) == Result::accepted);
        REQUIRE(pio.write_control(0, static_cast<std::uint8_t>(value)) == Result::requires_io);
        REQUIRE(pio.port(0).direction == value);
        REQUIRE_FALSE(pio.port(0).expects_direction);
        REQUIRE(pio.port(0).vector == 0xe0);
        REQUIRE(pio.port(0).interrupt_control == 0);
        REQUIRE(pio.port(1).vector == 0xfa);
        REQUIRE_FALSE(pio.port(1).mode.has_value());
        pio.reset();
        REQUIRE_FALSE(pio.port(0).mode.has_value());
        REQUIRE_FALSE(pio.port(0).direction.has_value());
        REQUIRE_FALSE(pio.port(0).expects_direction);
        REQUIRE(pio.port(0).vector == 0xe0);
    }
}

TEST_CASE("PIO mode changes clear stale direction programming") {
    using Result = emu::PioProgramming::Result;
    for (const auto mode : {0, 1, 2, 3}) {
        emu::PioProgramming pio;
        REQUIRE(pio.write_control(0, 0xcf) == Result::requires_io);
        REQUIRE(pio.write_control(0, 0xaa) == Result::requires_io);
        REQUIRE(pio.write_control(0, static_cast<std::uint8_t>((mode << 6) | 0x0f)) == Result::requires_io);
        REQUIRE(pio.port(0).mode == mode);
        REQUIRE_FALSE(pio.port(0).direction.has_value());
        REQUIRE(pio.port(0).expects_direction == (mode == 3));
    }
}

TEST_CASE("PIO B rejects every mode-2 command without changing programming state") {
    using Result = emu::PioProgramming::Result;
    for (const auto command : {0x8f, 0x9f, 0xaf, 0xbf}) {
        emu::PioProgramming pio;
        REQUIRE(pio.write_control(1, 0xfa) == Result::accepted);
        REQUIRE(pio.write_control(1, 0xcf) == Result::requires_io);
        REQUIRE(pio.write_control(1, 0x55) == Result::requires_io);
        REQUIRE(pio.write_control(1, 0x67) == Result::accepted);
        const auto before = pio.port(1);
        REQUIRE(pio.write_control(1, static_cast<std::uint8_t>(command)) == Result::unsupported_control);
        const auto after = pio.port(1);
        REQUIRE(after.vector == before.vector);
        REQUIRE(after.mode == before.mode);
        REQUIRE(after.direction == before.direction);
        REQUIRE(after.expects_direction == before.expects_direction);
        REQUIRE(after.mask == before.mask);
        REQUIRE(after.expects_mask == before.expects_mask);
        REQUIRE(after.interrupt_control == before.interrupt_control);
        REQUIRE(pio.write_control(0, static_cast<std::uint8_t>(command)) == Result::requires_io);
        REQUIRE(pio.port(0).mode == 2);
        // The same bytes remain valid payloads when a direction/mask is pending.
        REQUIRE(pio.write_control(1, 0xcf) == Result::requires_io);
        REQUIRE(pio.write_control(1, static_cast<std::uint8_t>(command)) == Result::requires_io);
        REQUIRE(pio.port(1).direction == command);
        REQUIRE(pio.write_control(1, 0x17) == Result::accepted);
        REQUIRE(pio.write_control(1, static_cast<std::uint8_t>(command)) == Result::accepted);
        REQUIRE(pio.port(1).mask == command);
    }
}

TEST_CASE("PIO reset cancels a pending direction byte on either port") {
    using Result = emu::PioProgramming::Result;
    for (unsigned index = 0; index < 2; ++index) {
        emu::PioProgramming pio;
        REQUIRE(pio.write_control(index, 0xfa) == Result::accepted);
        REQUIRE(pio.write_control(index, 0xcf) == Result::requires_io);
        REQUIRE(pio.port(index).expects_direction);
        pio.reset();
        REQUIRE(pio.port(index).vector == 0xfa);
        REQUIRE_FALSE(pio.port(index).expects_direction);
        REQUIRE(pio.write_control(index, 0xf8) == Result::accepted);
        REQUIRE(pio.port(index).vector == 0xf8);
        REQUIRE_FALSE(pio.port(index).direction.has_value());
    }
}
