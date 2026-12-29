# LCD function programming boundary

Current scope includes display control and DDRAM writes. See the
[panel result](LOCAL_INPUTS.md#panel-result) for subsequent startup progress.
The trace stops below are historical milestones.

## Wiring and controller evidence

The local `EmulatorII_Schematics.pdf` identified in SCANNER_IO.md includes
left-panel S-6153-001 sheets 7-3 and 7-5 (PDF pages 4 and 6), and scanner
interface S-6149-001 sheet 7-9 (PDF page 10). The connection chain is:

- IC47 Q7 inverted -> +SCBVD.D -> CN3.25 -> LCD connector CN4.6 (enable).
- Scanner SA0 -> CN3.24 -> LCD CN4.4 (register select).
- CN4.5 is grounded (write direction only).
- SDB7..SDB0 -> CN3.29..36 -> CN4.14..7, respectively.

SA0 is independent of SDB2; connector pins 24 and 34 are distinct.
The data-buffer sheet 7-7 and left-panel sheet 7-3 establish the data path.
No original schematic or rendered image is distributed here.

Command behavior follows the Hitachi [HD44780U manual, ADE-207-272(Z)](https://www.sparkfun.com/datasheets/LCD/HD44780.pdf),
sections on 4/8-bit transfers, function set, reset and Table 6.
HD44780 compatibility is a research hypothesis for the LCD216 module,
consistent with its interface and the observed function command. The actual
installed controller and oscillator have not been measured or identified.

## Implemented subset

`LcdFunctionProgramming` models function-set, display-control and character-memory writes. Display control (08–0F)
retains D/C/B in bits 2/1/0 through display_control(), without changing bus width
or the function record. The same nominal 148-tick execution guard applies.
There is no rendered cursor, blink or display yet. In 8-bit mode a
whole byte is decoded. In 4-bit mode the upper nibble of two consecutive
control writes forms a command; lower bus bits are ignored. Bus-width changes
apply only when the command is complete. Raw function bits are retained;
there is no rendered font or display geometry yet.

The model starts ready in 8-bit mode with no observed function command.
This is an explicit post-power-up research convention. It does not simulate
cold-start voltage conditions, the initial reset delay or the required
software power-up initialization sequence.

A completed function write makes the model busy for 148 scanner T-states
(37 microseconds at 4 MHz, based on the manual's nominal timing reference).
This is not a measurement of the original module's oscillator. A partial
4-bit transfer does not start that interval. The offline adapter timestamps
the upstream CPU output callback as its transaction time; electrical enable
edges, pulse widths and setup/hold times are not resolved.

Unsupported commands or data transfers, too-early writes, non-monotonic timestamps and
deadline overflow return explicit boundaries without changing model state.
Callers must stop at a result other than `accepted`. reset() restores the
research convention, not a validated hardware reset sequence.

## Offline trace integration

Only a non-overlapping BVD output is routed here. The port's low bit selects
control/data. A CPU input at BVD still pulses a write-only peripheral while
CPU bus data are unknown, so it stops as `unmodelled_lcd_bus_read`.
Other boundaries are `unmodelled_lcd_command`, `unmodelled_lcd_data`,
`unmodelled_lcd_busy` and `unmodelled_lcd_time`. Other scanner strobes and
all overlapping device selects keep their previous boundaries.

Synthetic tests cover width changes in both directions, nibble assembly,
RS selection independently of bus bit 2, exact busy deadlines, rejected
commands/data, reset/isolation, reversed time and overflow. The integration
suite exercises all four BVD aliases and a too-early second write.

Two verified local Main 2.3 / Scanner 3.1 runs produced identical CSV bytes.
Scanner step 76 now completes at PC 073A and T-state 1101. It reaches step
110, PC 0738, T-state 1454, output 0CBE, and stops with
`unmodelled_lcd_command` (byte 0C). Main remains at step 256, PC 000D.
This advances initialization; it does not establish cold boot, display text
or audio. Power-up and timing assumptions still require hardware validation.

## Display-control extension

The 0C command now completes. Two repeated verified local runs reach scanner
step 129, PC 072B, T-state 1659, port 2ABF and stop as
`unmodelled_lcd_data`. Main remains at step 256. All eight D/C/B combinations
are tested in 8- and 4-bit transfers, including reset, partial transfers and
busy-state preservation. That was the boundary before character-memory support.

## Character memory

The model initializes DDRAM with spaces and the counter at zero. Data writes
require an observed function set. DDRAM address commands and non-shifting
entry modes select where data goes and how the counter moves. In two-line
mode the counter crosses between 27 and 40 hex and wraps between 67 and 00.
Four-bit writes require both halves to target the same register. The nominal
data-write guard is 164 T-states, including 4 microseconds for address update
(Hitachi Table 6). CGRAM, clear/home and display shifts remain boundaries.

Two repeated verified local ROM traces pass the data write at scanner step
129 and reach the 256-step limit at PC 072F (2997 T-states).

## Before panel support

With display control and DDRAM writes implemented, the scanner passes
steps 110 and 129. The [extended run](LOCAL_INPUTS.md#extended-startup-baseline)
stopped at step 1409 on FFB0 (IC47 Q0). See the [panel result](LOCAL_INPUTS.md#panel-result).
