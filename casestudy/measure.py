"""Measures M1-M8 of PROTOCOL.md on two source trees WORK/before and WORK/after."""
import os, pathlib, re, shutil, statistics, subprocess, sys, time
here, work, cxxs = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3:]
RUNS, TICKS = int(os.environ.get("RUNS", 11)), os.environ.get("TICKS", "30000000")
MAXLOAD = float(os.environ.get("MAXLOAD", 2))
V = ("before", "after")
def run(*a, **k): return subprocess.run([str(x) for x in a], capture_output=True, text=True, errors="replace", **k)
def must(*a, **k):
    r = run(*a, **k)
    if r.returncode: sys.exit(f"FAILED {a}\n{r.stdout[-2000:]}{r.stderr[-4000:]}")
    return r
def quiet():
    waited = 0
    while os.getloadavg()[0] > MAXLOAD:
        time.sleep(10); waited += 10
        if waited >= 1800: print(f"   WARNING: load {os.getloadavg()[0]:.1f}, not quiet"); return
def head(t): print(f"\n== {t}", flush=True)
def spread(x):
    q = statistics.quantiles(x, n=10, method="inclusive")
    return f"{statistics.median(x):9.4f} [{q[0]:.4f} - {q[-1]:.4f}]"
def incs(v): return ["-isystem", work/v/"third_party", "-I", work/v/"src"]

head("environment")
print(re.search(r"model name\s*:\s*(.*)", open("/proc/cpuinfo").read()).group(1), "|", os.uname().release)
for c in cxxs: print(c, "|", must(c, "--version").stdout.splitlines()[0])
print(must("cmake", "--version").stdout.splitlines()[0], "| CMake Release |", f"RUNS={RUNS} TICKS={TICKS}")

head("M2 reach (siblings nameable / used) and M3 wiring artefacts")
FILES = {"cpu": ["cpu/cpu.cc", "cpu/opcodes.cc", "cpu/opcode_mapping.cc"], "video": ["video/video.cc"], "mmu": ["mmu.cc"],
         "timer": ["timer.cc"], "debugger": ["debugger.cc"], "input": ["input.cc"], "serial": ["serial.cc"], "cartridge": ["cartridge/cartridge.cc"]}
def read(v, f): return (work/v/"src"/f).read_text()
spec = read("after", "gameboy_group.h")
for comp, fs in FILES.items():
    b = "".join(read("before", f) for f in fs); a = "".join(read("after", f) for f in fs)
    used_b = set(re.findall(r"\b(?:gb|gameboy)\.(\w+)", b)) & set(FILES)
    can_b = len(FILES) - 1 if re.search(r"Gameboy& \w+", b) else 0
    entry = re.search(r'cg::instance<"%s",(.*?)(?=cg::instance<|>>>;)' % comp, spec, re.S).group(1)
    m = re.search(r"cg::sees<([^>]*)>", entry)
    can_a = set(re.findall(r'"(\w+)"', m.group(1))) if m else set()
    used_a = set(re.findall(r'see\("(\w+)"_i\)', a))
    print(f"  {comp:10} before {can_b} / {len(used_b)}   after {len(can_a)} / {len(used_a)}   {' '.join(sorted(used_a))}")
    if used_a != used_b: print("   NOTE: used siblings differ", used_b ^ used_a)
for v in V:
    src = {p: p.read_text() for p in (work/v/"src").rglob("*") if p.suffix in (".h", ".cc")}
    alltext = "\n".join(src.values())
    print(f"  {v:7} Gameboy& members {len(re.findall(r'^    Gameboy& \w+;', alltext, re.M))}, constructor parameters Gameboy& "
          f"{sum(len(re.findall(r'^    \w+\(Gameboy& ', t, re.M)) for p, t in src.items() if p.suffix == '.h')}, friend declarations "
          f"{len(re.findall(r'friend (?:class|struct) \w+;', alltext))} (templates {len(re.findall(r'<class> friend struct', alltext))}), component files including gameboy.h "
          f"{sum('gameboy.h\"' in t for p, t in src.items() if p.name not in ('gameboy.cc', 'gameboy_prelude.h'))}")

head("M4 change size")
must("git", "-C", work/"after", "add", "-A")
print(must("git", "-C", work/"after", "diff", "--cached", "--stat=100", "--", ".", ":!third_party").stdout.rstrip())
print("  ignoring whitespace-only changes:", must("git", "-C", work/"after", "diff", "--cached", "-w", "--shortstat", "--", ".", ":!third_party").stdout.strip())
s = spec[spec.index("struct GameboySpec"):]; print("  lines of struct GameboySpec:", s[:s.index("\n};")].count("\n") + 2)

for c in cxxs:
    tag = c.replace("/", "_")
    out = {v: work/f"build-{v}-{tag}" for v in V}
    head(f"{c}: M7 build time, single job, seconds, median [min - max] of 3")
    times = {v: [] for v in V}
    quiet()
    for i in range(3):
        for v in (V if i % 2 == 0 else V[::-1]):
            shutil.rmtree(out[v], ignore_errors=True)
            must("cmake", "-S", work/v, "-B", out[v], "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_CXX_COMPILER={c}")
            t = time.monotonic(); r = must("make", "-C", out[v], "-j1", "gbemu-test"); times[v].append(time.monotonic() - t)
            if i == 0: print(f"  {v:7} warnings: {(r.stdout + r.stderr).count('warning:')}")
    for v in V: print(f"  {v:7} {statistics.median(times[v]):.1f} [{min(times[v]):.1f} - {max(times[v]):.1f}]")
    tu = {v: [] for v in V}
    for i in range(3):
        for v in V:
            t = time.monotonic(); must(c, "-std=c++23", "-O3", "-DNDEBUG", *incs(v), "-c", work/v/"src/gameboy.cc", "-o", os.devnull); tu[v].append(time.monotonic() - t)
    print("  gameboy.cc alone (holds the group):", ", ".join(f"{v} {statistics.median(tu[v]):.2f}" for v in V))
    for v in V:
        must(c, "-std=c++23", "-O3", "-DNDEBUG", *incs(v), here/"harness.cpp", out[v]/"libgbemu-core.a", "-o", out[v]/"harness")

    head(f"{c}: M1 behaviour")
    roms = sorted((work/"before/scripts/test_roms").iterdir()); same = 0; bad = 0
    for v in V:
        if (work/v/"build").is_symlink(): (work/v/"build").unlink()
        (work/v/"build").symlink_to(out[v])
        r = run("./scripts/run_test_roms", cwd=work/v); print(f"  {v:7} {r.stdout.count('Passed')} of {len(roms)} ROMs pass, exit {r.returncode}")
    for rom in roms:
        got = {}
        for v in V:
            t = subprocess.run([out[v]/"gbemu-test", rom, "--headless", "--print-serial-output", "--exit-on-infinite-jr"], capture_output=True)
            h = subprocess.run([out[v]/"harness", "hash", rom, TICKS], capture_output=True)
            if h.returncode: sys.exit(f"harness failed: {rom}")
            got[v] = (t.stdout, t.returncode, h.stdout, re.search(rb"frames=.*", h.stderr).group(0))
        eq = got["before"] == got["after"]; same += eq
        print(f"  {rom.name:28} {'equal' if eq else 'DIFFERENT'}  serial {len(got['after'][0])} bytes  {got['after'][3].decode()}")
    print(f"  {same} of {len(roms)} ROMs: serial output, exit code, frame hash and RAM hash identical")

    head(f"{c}: M5 run time, seconds for {TICKS} ticks, median [p10 - p90] of {RUNS} interleaved runs")
    for rom in (roms[5], roms[8]):   # 06-ld r,r: CPU-bound; 09-op r,r: longest-running
        quiet(); load = os.getloadavg()[0]; t = {v: [] for v in V}
        for i in range(RUNS):
            for v in (V if i % 2 == 0 else V[::-1]):
                r = must(out[v]/"harness", "time", rom, TICKS); t[v].append(float(re.search(r"\d+\.\d{6}", r.stderr).group(0)))
        print(f"  {rom.name} (load at start {load:.1f})")
        for v in V: print(f"    {v:7} {spread(t[v])}   raw {' '.join(f'{x:.4f}' for x in t[v])}")
        print(f"    after/before, median of the paired ratios: {statistics.median(a / b for a, b in zip(t['after'], t['before'])):.4f}")
    if shutil.which("valgrind"):
        for v in V:
            r = must("valgrind", "--tool=callgrind", "--callgrind-out-file=/dev/null", out[v]/"harness", "time", roms[5], "1000000")
            print(f"    {v:7} instructions for 1000000 ticks: {re.search(r'Collected\s*:\s*(\d+)', r.stderr).group(1)}")
    else: print("    valgrind is not installed: no instruction counts")

    head(f"{c}: M6 size")
    for v in V:
        x = out[v]/"stripped"; must("strip", "-o", x, out[v]/"gbemu-test")
        print(f"  {v:7} " + " ".join(f"{a}={b}" for a, b in zip(("text", "data", "bss"), must("size", x).stdout.splitlines()[1].split())))

    head(f"{c}: M8 seeded violations")
    M8 = [
     ("1 timer reads through the MMU, to which it has no edge",
      ("timer.cc", "    u8 new_divider", "    gb.mmu.read(Address(0xFF07));\n    u8 new_divider"),
      [("timer.cc", "    u8 new_divider", "    self().see(\"mmu\"_i).read(Address(0xFF07));\n    u8 new_divider")]),
     ("2 the MMU uses the debugger: a cycle the rule forbids",
      ("mmu.cc", "        gb.input.write", "        gb.debugger.set_enabled(true);\n        gb.input.write"),
      [("mmu.cc", "        self().see(\"input\"_i).write", "        self().see(\"debugger\"_i).set_enabled(true);\n        self().see(\"input\"_i).write"),
       ("gameboy_group.h", '"input", "serial">', '"input", "serial", "debugger">')]),
     ("3 the serial port is missing",
      ("gameboy.h", "    Serial serial;\n", ""),
      [("gameboy_group.h", '        cg::instance<"serial", Serial, cg::construct<&params::options>>,\n', "")])]
    for title, b, a in M8:
        print(" ", title)
        for v, edits in (("before", [b]), ("after", a)):
            tree = work/"seeded"; shutil.rmtree(tree, ignore_errors=True); shutil.copytree(work/v, tree, symlinks=True)
            for f, old, new in edits:
                p = tree/"src"/f; t = p.read_text()
                if t.count(old) != 1: sys.exit(f"M8 edit does not apply: {v} {f}")
                p.write_text(t.replace(old, new))
            f = "timer.cc" if title[0] == "1" else "mmu.cc"
            r = run(c, "-std=c++23", "-isystem", tree/"third_party", "-I", tree/"src", "-fsyntax-only", tree/"src"/f)
            msg = [l for l in r.stderr.splitlines() if "error" in l]
            pick = next((l for l in msg if "classgroup:" in l or "reaches_v" in l), msg[0] if msg else "")
            print(f"    {v:7} {'compiles' if r.returncode == 0 else 'rejected: ' + re.sub(r'^.*?error: ', '', pick)[:190]}")
    shutil.rmtree(work/"seeded", ignore_errors=True)
print("\ndone")
