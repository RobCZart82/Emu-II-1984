// SPDX-License-Identifier: AGPL-3.0-only
#include "core/main_memory.hpp"
#include "core/devices/panel_outputs.hpp"
#include "core/devices/ctc_programming.hpp"
#include "core/devices/pio_programming.hpp"
#include "core/devices/lcd_function_programming.hpp"
#include "core/scanner_memory.hpp"
#include "core/scanner_io.hpp"
#include <z80.h>

#include <array>
#include <charconv>
#include <string_view>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <type_traits>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
struct UnmodelledPort {
    const char* direction;
    std::uint16_t address;
};

struct UnmodelledMemory {
    const char* direction;
    std::uint32_t address;
};

template<class Memory>
class TraceCpu : public z80::z80_cpu<TraceCpu<Memory>> {
public:
    explicit TraceCpu(Memory& memory) : memory_(memory) {}

    z80::fast_u8 on_read(z80::fast_u16 address) {
        const auto addr = static_cast<std::uint16_t>(address);
        if constexpr (std::is_same_v<Memory, emu::MainMemory>) {
            check_memory(addr, "read");
            return memory_.read(emu::MainMemory::Bus::cpu, addr);
        } else
            return memory_.read(addr);
    }

    void on_write(z80::fast_u16 address, z80::fast_u8 value) {
        const auto addr = static_cast<std::uint16_t>(address);
        const auto byte = static_cast<std::uint8_t>(value);
        if constexpr (std::is_same_v<Memory, emu::MainMemory>) {
            check_memory(addr, "write");
            memory_.write(emu::MainMemory::Bus::cpu, addr, byte);
        }
        else
            memory_.write(addr, byte);
    }

    z80::fast_u8 on_input(z80::fast_u16 port) {
        if constexpr (std::is_same_v<Memory, emu::ScannerMemory>) {
            const auto selected = scanner_selection(static_cast<std::uint16_t>(port));
            if (selected.strobe == emu::ScannerStrobe::bvd)
                throw UnmodelledPort{"lcd_bus_read", static_cast<std::uint16_t>(port)};
            if (selected.strobe)
                throw UnmodelledPort{"scanner_strobe", static_cast<std::uint16_t>(port)};
        }
        throw UnmodelledPort{"in", static_cast<std::uint16_t>(port)};
    }

    void on_output(z80::fast_u16 port, z80::fast_u8 value) {
        if constexpr (std::is_same_v<Memory, emu::MainMemory>) {
            const auto low_port = port & 0xffu;
            if (low_port >= 0x68 && low_port <= 0x6b) {
                memory_.write_page_port(static_cast<std::uint16_t>(port),
                                        static_cast<std::uint8_t>(value));
                return;
            }
        }
        if constexpr (std::is_same_v<Memory, emu::ScannerMemory>) {
            const auto selected = scanner_selection(static_cast<std::uint16_t>(port));
            if (selected.strobe == emu::ScannerStrobe::bvd) {
                using Result = emu::LcdFunctionProgramming::Result;
                const auto result = lcd_.write((port & 1u) != 0, static_cast<std::uint8_t>(value), ticks);
                if (result == Result::accepted) return;
                const char* boundary = result == Result::busy ? "lcd_busy"
                    : result == Result::invalid_time ? "lcd_time"
                    : result == Result::requires_data ? "lcd_data" : "lcd_command";
                throw UnmodelledPort{boundary, static_cast<std::uint16_t>(port)};
            }
            if (panel_.write(selected, static_cast<std::uint8_t>(value))) return;
            if (selected.strobe)
                throw UnmodelledPort{"scanner_strobe", static_cast<std::uint16_t>(port)};
            if (selected.pio && (port & 1u) != 0) {
                // Alternate wiring: bit 1 selects A/B, bit 0 control/data.
                const auto result = pio_.write_control(static_cast<unsigned>((port >> 1) & 1u),
                                                      static_cast<std::uint8_t>(value));
                if (result == emu::PioProgramming::Result::accepted) return;
                if (result == emu::PioProgramming::Result::requires_io)
                    throw UnmodelledPort{"pio_mode", static_cast<std::uint16_t>(port)};
                if (result == emu::PioProgramming::Result::requires_interrupts)
                    throw UnmodelledPort{"pio_interrupts", static_cast<std::uint16_t>(port)};
                throw UnmodelledPort{"out", static_cast<std::uint16_t>(port)};
            }
            if (selected.ctc) {
                const auto result = ctc_.write(static_cast<unsigned>(port & 3u),
                                               static_cast<std::uint8_t>(value));
                if (result == emu::CtcProgramming::Result::accepted) return;
                if (result == emu::CtcProgramming::Result::unsupported_vector_channel)
                    throw UnmodelledPort{"out", static_cast<std::uint16_t>(port)};
                throw UnmodelledPort{"ctc_timing", static_cast<std::uint16_t>(port)};
            }
        }
        throw UnmodelledPort{"out", static_cast<std::uint16_t>(port)};
    }

    void on_tick(unsigned elapsed) { ticks += elapsed; }
    std::uint64_t ticks = 0;

private:
    static emu::ScannerIoSelection scanner_selection(std::uint16_t port) {
        const auto selected = emu::decode_scanner_io(port);
        // Stop before applying any single-device side effect on overlapping selects.
        if (selected.overlaps()) throw UnmodelledPort{"scanner_overlap", port};
        return selected;
    }

    void check_memory(std::uint16_t address, const char* direction) const {
        if (!memory_.is_mapped(emu::MainMemory::Bus::cpu, address)) {
            throw UnmodelledMemory{direction,
                memory_.physical_address(emu::MainMemory::Bus::cpu, address)};
        }
    }

    Memory& memory_;
    emu::PanelOutputs panel_;
    emu::CtcProgramming ctc_;
    emu::PioProgramming pio_;
    emu::LcdFunctionProgramming lcd_;
};

template<class Memory>
void trace(const char* name, Memory& memory, unsigned max_steps) {
    TraceCpu<Memory> cpu(memory);
    for (unsigned step = 1; step <= max_steps; ++step) {
        const auto pc = cpu.get_pc();
        try {
            cpu.on_step();
        } catch (const UnmodelledPort& port) {
            std::cout << name << ',' << step << ',' << pc << ",," << cpu.ticks
                      << ",unmodelled_" << port.direction << ',' << port.address << ",\n";
            return;
        } catch (const UnmodelledMemory& access) {
            std::cout << name << ',' << step << ',' << pc << ",," << cpu.ticks
                      << ",unmodelled_memory_" << access.direction << ",,"
                      << access.address << '\n';
            return;
        }
        const bool halted = cpu.on_is_halted();
        const char* event = halted ? "halt" : step == max_steps ? "step_limit" : "step";
        std::cout << name << ',' << step << ',' << pc << ',' << cpu.get_pc()
                  << ',' << cpu.ticks << ',' << event << ",,\n";
        if (halted) return;
    }
}
} // namespace

int main(int argc, char** argv) {
    unsigned max_steps = 256;
    if (argc != 1) {
        bool valid = false;
        if (argc == 3 && std::string_view(argv[1]) == "--max-steps") {
            const std::string_view argument(argv[2]);
            const auto end = argument.data() + argument.size();
            const auto result = std::from_chars(argument.data(), end, max_steps);
            valid = result.ec == std::errc{} && result.ptr == end
                && max_steps >= 1 && max_steps <= 1000000;
        }
        if (!valid) {
            std::cerr << "Usage: z80_rom_trace [--max-steps 1..1000000]\n";
            return 2;
        }
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1) return 1;
#endif
    std::array<std::uint8_t, 8192> main_bytes{}, scanner_bytes{};
    if (!std::cin.read(reinterpret_cast<char*>(main_bytes.data()), main_bytes.size()) ||
        !std::cin.read(reinterpret_cast<char*>(scanner_bytes.data()), scanner_bytes.size()) ||
        std::cin.get() != std::char_traits<char>::eof() || std::cin.bad()) {
        std::cerr << "Expected exactly two 8192-byte ROM images on stdin\n";
        return 1;
    }
    emu::MainMemory main_memory;
    emu::ScannerMemory scanner_memory;
    main_memory.load_rom(main_bytes);
    scanner_memory.load_rom(scanner_bytes);
    std::cout << "cpu,step,pc_before,pc_after,t_states,event,port,memory_address\n";
    trace("main", main_memory, max_steps);
    trace("scanner", scanner_memory, max_steps);
    return std::cout ? 0 : 1;
}
