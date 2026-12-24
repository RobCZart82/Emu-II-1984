# Development status

## M0 — in progress

- [x] M0-01: supplied documentation/license package preserved on main.
- [x] M0-02: pinned reference hardware-map extraction (not hardware validation).
- [x] M0-03: format notes and conservative filename/length hints with synthetic tests.
- [ ] M0-04: dual-instance instruction probe and dependency audit added. Runtime adoption and device scheduling remain open.
- [x] M0-05: ROM metadata matrix; all combinations explicitly untested.
- [x] M0-06: CMake/Catch2 memory, format and synthetic CPU tests.
- [x] M0-07: initial risk register.
- [ ] M0-08: pull request review and platform build results.

## Startup audit and priorities — 2026-12-24

At db0dd4c both CPUs exhaust the default 256-step budget. With a larger
budget they encounter distinct I/O boundaries. See the [reproduction
notes](LOCAL_INPUTS.md#extended-startup-baseline) and [log](DEVELOPMENT_LOG.md).
The [scheduler](SCHEDULER.md) is separate from these probes. Comparing the
two step counts cannot establish which device acts first on real hardware.

### M1 work in order

1. **Scanner panel write (FFB0).** Start here because the [decoder](SCANNER_IO.md)
   already isolates IC47 Q0. Follow -SCWL0.D through CN3 to the receiving
   circuit. Verify board revision, latch edge, bit order and polarity before
   storing state. Test consecutive writes, aliases, reads and overlapping
   selects. Only a verified single selection may update the latch. Leave
   unverified operations explicit. No graphical panel is needed.
2. **Main serial interface (CA06).** The [reference map](HARDWARE_MAP.md)
   suggests SCN2651. Verify chip select and register wiring against schematics
   and the device manual. Test reset and register sequencing with synthetic
   writes. Stop on unsupported status, timing or peer behaviour. Never fake
   a ready flag to make the ROM advance.
3. **Repeat the extended trace after each change.** Require identical runs,
   a synthetic regression for the old stop and an explained next event.
   Check the unaffected CPU against its baseline. Investigate loops even
   when a larger budget is exhausted. Expand LCD commands only when needed.
4. **Shared time.** Integrate cycle-aware CPU execution with scheduled
   devices before crossing a peer or timing dependency. Bring this forward
   if either probe needs it. Verify clock ratios, CTC counters, PIO transfers,
   IRQ ordering, PROM mapping and DMA ownership. Require repeatable joint
   traces across reset before claiming coordinated startup.

### From startup to a first REAPER test

- **M2** — Demonstrate a verified ROM/OS combination loading from local
  media. Check disk transfers and sample RAM contents against known inputs.
- **M3** — Test one digital voice offline first. Check addressing, decoding,
  pitch, looping and note release with synthetic fixtures.
- **Early host test** — Once that path works, connect MIDI and stereo output
  in a minimal VST3. In REAPER check silence before note-on, bounded nonzero
  output, note-off and repeatability across block sizes. Record whether the
  test used a fixture or the booted firmware. Only the latter demonstrates
  the firmware path.
- Complete eight-voice behaviour, measured analog modelling (M4), full host
  integration (M5) and release validation (M6) separately.

No firmware boot, audio engine, plug-in or release has been demonstrated.
