# Case study results: gbemu

Measured on 2026-12-28 with `reproduce.sh`, both versions built by the same compilers with the
project's CMake Release configuration. AMD Ryzen 7 2700X, Ubuntu 26.04.1, g++ 15.2.0, clang++ 21.1.8.
Raw output: `results_raw.txt`. Measures M1-M9 are defined in `PROTOCOL.md`.

## Answers

- **Q1** Yes. All wiring moved into one class group and every behaviour check is identical. The change
  is large: 1,521 lines added and 1,298 removed in 18 files, for a group specification of 26 lines.
- **Q2** Yes. Five components could each name all 7 siblings; each can now name exactly those it uses.
- **Q3** No additional instructions per tick (difference 0 to -0.1 %). As built, g++ runs 4 to 5 % slower
  and clang++ 1 to 2.5 %. For g++, code placement alone moves the unchanged program by as much; clang++
  was not examined. Build time +10 %, code size +0.7 to +1.2 %, object size unchanged.
- **Q4** See "What got worse".

## M1 Behaviour (both compilers)

| | before | after |
|---|---|---|
| ROMs passing | 11 of 11 | 11 of 11 |
| serial output, exit code, frame hash, RAM hash | | identical for 11 of 11 |

Hashes cover 30 million ticks per ROM, 1,189 to 1,268 frames. None of the ROMs has cartridge RAM, so
the RAM hash is that of an empty buffer and checks nothing. The interactive debugger and the SDL front
end were not exercised: the first is converted but untested, the second was not built (no SDL3).

## M2 Reach (siblings nameable / used)

| | CPU | Video | MMU | Timer | Debugger | Input, Serial, Cartridge |
|---|---|---|---|---|---|---|
| before | 7 / 1 | 7 / 2 | 7 / 6 | 7 / 1 | 7 / 2 | 0 / 0 |
| after | 1 / 1 | 2 / 2 | 6 / 6 | 1 / 1 | 2 / 2 | 0 / 0 |

## M3 Wiring artefacts

| | before | after |
|---|---|---|
| `Gameboy&` members | 5 | 0 |
| constructor parameters `Gameboy&` | 5 | 0 |
| `friend` declarations | 7 | 8 (each lets a coordination mixin use its own component's state) |
| component files including `gameboy.h` | 6 | 0 (they include `gameboy_group.h`, which includes every component) |

## M5 Run time

Seconds for 30 million ticks, median [p10 - p90] of 11 interleaved runs, load average 1.0 to 1.2.

| | before | after | paired ratio |
|---|---|---|---|
| g++, 06-ld r,r | 3.627 [3.573 - 3.697] | 3.805 [3.781 - 3.824] | 1.050 |
| g++, 09-op r,r | 3.674 [3.658 - 3.764] | 3.850 [3.810 - 3.874] | 1.040 |
| clang++, 06-ld r,r | 3.609 [3.569 - 3.667] | 3.638 [3.608 - 3.687] | 1.008, inside the spread: no measurable difference |
| clang++, 09-op r,r | 3.629 [3.589 - 3.639] | 3.708 [3.644 - 3.726] | 1.025, just outside the spread |

### Instruction counts

Callgrind (valgrind 3.26.0), `callgrind.sh`, raw output `callgrind_raw.txt`. Instructions per tick are the
difference between runs of 3 and 1 million ticks, divided by 2 million, so that start-up cancels out.

| | before | after | difference |
|---|---|---|---|
| g++, 06-ld r,r | 1,360.86 | 1,360.56 | -0.02 % |
| g++, 09-op r,r | 1,352.30 | 1,350.99 | -0.10 % |
| clang++, 06-ld r,r | 1,154.47 | 1,154.47 | 0.00 % |
| clang++, 09-op r,r | 1,144.59 | 1,144.59 | 0.00 % |

With clang++ the totals of whole runs differ by about 100 instructions in 1.3 to 3.6 billion.

### Follow-up: where does the g++ difference come from?

Not planned in the protocol; done after the results were known. `layout.py`, raw output `layout_gcc.txt`,
g++, ROM 06, 10 million ticks.

- **No extra load per access.** `see("mmu")` compiles to one load of the group pointer, as `gb.mmu` did.
  Of 864 functions present in both builds, 844 have the same instruction sequence, among them the
  CPU's tick, the opcode dispatch and `Video::tick`. The rest differ mainly in what g++ inlined
  (`MMU::write`, `MMU::read`).
- **Link order alone moves the unchanged program by 5.6 %** (medians 1.310 to 1.384 s over ten random
  orders of the same object files). The converted program ranges from 1.322 to 1.397 s. The median over
  the ten orders is 1.341 s before and 1.366 s after: 1.9 %, with widely overlapping ranges.
- **With functions aligned to 64 bytes** the medians are 1.316 s and 1.326 s: 0.8 %, inside the spread.

The converted program does not execute more instructions, so the 4 to 5 % of the main measurement is not
extra work. It is within what code placement does to this program, and most of it disappears when
placement is varied or fixed. That placement is the cause is the likely explanation, not a proven one:
cache and branch behaviour was not measured. The main measurement compares one layout per version; its
p10-p90 range does not include this effect.

## M6, M7 Size and build time

| | g++ before | g++ after | clang++ before | clang++ after |
|---|---|---|---|---|
| text, bytes | 159,099 | 160,207 | 137,774 | 139,439 |
| data / bss, bytes | 19,360 / 464 | 19,368 / 472 | 18,656 / 88 | 18,664 / 96 |
| `sizeof(Gameboy)` | 50,344 | 50,344 | 50,344 | 50,344 |
| clean build, one job, s | 11.8 | 13.0 | 16.6 | 18.2 |
| `gameboy.cc` alone, s | 0.55 | 0.65 | 0.82 | 0.95 |

## M8 Seeded violations

| | before | after |
|---|---|---|
| timer uses the MMU without an edge | compiles | rejected, names the missing edge |
| MMU uses the debugger, against the rule | compiles | rejected; g++ says only "static assertion failed", clang++ prints the rule |
| serial port missing | rejected | rejected: no gain here |

## M9 What got worse or did not work

1. **Methods have to move.** Only coordination methods can follow edges, so every method that reaches a
   sibling, directly or through another method, leaves its class: 614 of 649 CPU methods, 6 of 8 in the
   MMU, 6 of 25 in Video, 6 of 17 in the debugger, 1 of 10 in the timer. In the CPU nearly all of them
   move because fetching a byte needs the MMU. The 512 opcode table entries moved as one block.
2. **Moved code is noisier.** Own state is written `self().a` instead of `a`, and each definition gains a
   `template <class S>` line.
3. **The CPU needs three mixins**, one per source file. An explicit instantiation has to see all
   definitions of a mixin, so one mixin cannot be spread over three files. Because the mixins call each
   other, formerly private CPU methods are now public.
4. **Private state needs a friend template** per mixin.
5. **`const` now propagates to siblings.** `MMU::read` is const and called a non-const `Video::read`
   through the reference. `Video::read` had to become const. It does not modify anything.
6. **`Tile` took an `MMU&`** and called `read`, which is no longer a member of `MMU`. Its constructor
   became a template and moved into the header.
7. **The cartridge's class is chosen at run time**, which an instance cannot express. It sits in a
   `CartridgeSlot` that holds the pointer.
8. **A constructor argument of reference type** (`Options&`) needs `std::reference_wrapper` in `params`.
9. **clang++ `-Weverything` warned** about undefined templates until `extern template` declarations
   were added, one per mixin.

The library did not have to be changed.

## Limits

One program of 6 kLOC, chosen and converted by us; the conversion was done largely by a script and says
nothing about the effort of a manual one. The rule "the debugger is not reachable" and the seeded
violations are ours.
