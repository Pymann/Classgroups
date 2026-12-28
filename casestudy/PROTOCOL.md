# Case study protocol

Written on 2026-12-28, before any line of the subject program was changed and
before it was built or measured. Later changes to this file are listed at the end
under "Deviations", never edited in silently.

## Subject

- Program: gbemu, a Game Boy emulator by Jonathan Gilchrist,
  https://github.com/jgilchrist/gbemu
- Version: commit 26fbc1f5e265a221a7ede09f242b2353b44ff150 (9 Nov 2026)
- Licence: BSD 3-Clause. The study keeps the copyright notice, does not use the
  project's name to endorse anything, and ships its change as a patch against the
  pinned commit together with the licence text.
- Size: about 6,100 lines of C++23 in `src/`.

## Why this program

Candidates considered: (a) a third-party program with hand-wired long-lived
components, (b) a cluster of the AIML compiler (C++, one `CompilerContext&` passed
through 1,361 parameter positions), (c) a C++ port of an AIML application that
already uses class groups.

(c) would measure a program we wrote for the purpose, (b) a program of the paper's
author with no component structure to begin with (a context object, not a group of
peers), so the result would mostly show an extraction of classes. (a) is code
that neither the author nor the library influenced. gbemu was chosen among such
programs because

1. its subsystems (CPU, MMU, video, timer, input, serial, cartridge, debugger) are
   a fixed set of long-lived objects with cyclic dependencies, which is the case
   class groups address;
2. it is wired by a back reference: each component holds `Gameboy&`, and `Gameboy`
   declares the components as friends, so every component can reach every other;
3. it has its own tests that run headless (eleven Blargg CPU test ROMs, driven by
   `scripts/run_test_roms`), so equal behaviour can be shown with tests we did not
   write;
4. it is small enough to convert completely and permissively licensed.

Known threat: one program, chosen by us, of 6 kLOC. The result is an existence
proof and a cost measurement, not evidence about maintenance in teams.

## Questions

- Q1 Can the wiring of an existing program be moved into a class group without
  changing behaviour, and how large is the change?
- Q2 Does the declared topology narrow what each component can reach, and by how
  much (reachable vs. used collaborators)?
- Q3 What does it cost: run time, binary size, build time?
- Q4 What does not work or gets worse?

## Procedure

1. Build the pinned commit unchanged ("before"). Record compiler versions and flags
   (the project's own CMake Release configuration; the same for "after").
2. Take all "before" measurements (below).
3. Convert the wiring to a class group using `classgroup.hpp` as published in
   Pymann/Classgroups. Rules for the conversion:
   - no change to emulation logic, only to how components obtain each other;
   - the public interface of `Gameboy` stays, so the project's front ends and the
     measuring harness compile unchanged;
   - if the library has to be changed to make the conversion possible, that is
     recorded as a finding and the library's own tests are re-run.
4. Build "after" with the same compilers and flags. Take the same measurements.
5. Everything is driven by one script, `reproduce.sh`, which clones the pinned
   commit, measures, applies the patch, measures again and prints the tables.

## Measures (fixed in advance)

M1 Behaviour.
  - the project's test script: number of passing ROMs out of 11, before and after;
  - serial output of each ROM run byte-identical before/after;
  - a harness of ours (same source for both versions, uses only the public
    `Gameboy` interface): run each ROM for a fixed number of ticks, hash every
    frame buffer handed to the vblank callback and the cartridge RAM at the end;
    hashes must be equal. This is our addition and is reported as such.

M2 Reach. For each component: number of sibling components it *can* name through
   its wiring (before: via `Gameboy&` and friendship; after: its `sees` list) and
   the number it *does* use (distinct siblings actually accessed in its source).
   Counted from the source by a script; the counting rule is "distinct
   `gb.<member>` / `see("<name>")` targets per component".

M3 Wiring artefacts. Counts before/after of: back-reference members (`Gameboy&`),
   constructor parameters that carry a collaborator or the context, `friend`
   declarations used for wiring, includes of `gameboy.h` from component files.

M4 Change size. `git diff --stat` against the pinned commit: files touched, lines
   added, lines removed, without the library header; plus the lines of the group
   specification itself.

M5 Run time. Harness with a fixed tick count on two ROMs (one CPU-bound test ROM,
   and the longest-running one), 11 interleaved runs per version, median and
   10th-90th percentile; plus Callgrind instruction count for one shorter run.
   Two compilers if both build the project (it requires C++23).

M6 Size. `size` of the stripped test binary (text, data, bss); `sizeof(Gameboy)`.

M7 Build time. Clean build of the core library and test front end, single job,
   median of three, per compiler; also the time of the single translation unit that
   contains the group specification.

M8 Enforcement. Three seeded violations (a component uses a sibling it has no
   edge to; a cycle forbidden by an architecture rule; a missing instance):
   each must compile before (where expressible) and be rejected after.

M9 Negative findings. Anything that could not be converted, needed a workaround,
   became longer or harder to read, or measured worse. Collected while working,
   reported in full.

## Reading the results

No threshold decides "success". A run-time or size difference is reported as
measured, with the spread; differences inside the spread are reported as "no
measurable difference", not as a win. If behaviour differs in any M1 check, the
conversion counts as failed until fixed, and the failure is reported.

## Deviations

1. 2026-12-28: measured on an AMD Ryzen 7 2700X with g++ 15.2.0 and clang++ 21.1.8, not on a cloud VM.
2. 2026-12-28: the unchanged program was built with g++ and its 11 test ROMs were run once at 20:41 CET.
   This protocol was committed at 20:46 CET, so "before it was built or measured" in its first paragraph
   is not accurate. No change had been made to the program by then. All "before" figures in RESULTS.md
   come from the later full run.
3. 2026-12-28: the instruction counts (M5) were taken after the main run, because valgrind was installed
   later. They cover two ROMs and two run lengths instead of one shorter run. `callgrind.sh` counts on the
   binaries of the main run.
4. 2026-12-28: M2 and M3 are counted by `measure.py`. It counts all `friend` declarations; the baseline
   listed wiring (5) and state access (2) separately.
5. 2026-12-28: before the full run, a trial with 2 runs and 2 million ticks tested the scripts.
   Its figures are not used.
6. 2026-12-28: `layout.py` was added after the results were known, to look for the cause of the g++
   run-time difference. It is reported separately from M5.
