"""Follow-up to M5: is the g++ difference code placement?  python3 -I layout.py WORKDIR HARNESS.cpp OUTDIR"""
import re,subprocess,sys,random,statistics,pathlib,collections,os
W=pathlib.Path(sys.argv[1]); H=sys.argv[2]; out=pathlib.Path(sys.argv[3]); out.mkdir(exist_ok=True)
V=("before","after"); C="g++-15"; rom=W/"before/scripts/test_roms/06-ld r,r.gb"
def sh(*a): 
    r=subprocess.run([str(x) for x in a],capture_output=True,text=True,errors="replace")
    if r.returncode: sys.exit(f"{a}\n{r.stderr[-1500:]}")
    return r
# 1. function by function: same instruction sequence (operands without offsets/addresses)?
def funcs(v):
    d={}
    for o in (W/f"build-{v}-{C}").rglob("gbemu-core.dir/**/*.o"):
        cur=None
        for l in sh("objdump","-dC","--no-show-raw-insn",o).stdout.splitlines():
            m=re.match(r"[0-9a-f]+ <(.*)>:$",l)
            if m:
                n=re.sub(r"(CpuExec|CpuOpcodes|CpuOpcodeTable)<.*> >::","CPU::",m[1])
                n=re.sub(r"MmuBus<.*> >::","MMU::",n); n=re.sub(r"VideoRender<.*> >::","Video::",n)
                n=re.sub(r"TimerTick<.*> >::","Timer::",n); n=re.sub(r"DebuggerCommands<.*> >::","Debugger::",n)
                cur=d.setdefault(n,[]); continue
            m=re.match(r"\s+[0-9a-f]+:\s+(\S+)",l)
            if m and cur is not None and not m[1].startswith("nop") and m[1] not in("cs","data16","xchg"): cur.append(m[1])
    return d
b,a=funcs("before"),funcs("after"); common=set(a)&set(b)
same=sum(a[n]==b[n] for n in common)
print(f"functions in both: {len(common)}, same instruction mnemonics: {same}")
diff=sorted(((len(a[n])-len(b[n]),n) for n in common if a[n]!=b[n]),key=lambda x:-abs(x[0]))
for d,n in diff[:25]: print(f"  {d:+5d} ({len(b[n])} -> {len(a[n])}) {n[:90]}")
print("  hot:",{n:(len(b.get(n,[])),len(a.get(n,[]))) for n in ["CPU::tick()","CPU::handle_interrupts()","CPU::execute_normal_opcode(unsigned char, unsigned short)","MMU::read(Address const&) const","MMU::write(Address const&, unsigned char)","MMU::read_io(Address const&) const","Video::tick(Cycles)","Timer::tick(unsigned int)","Debugger::cycle()"]})
# 2. run time over layouts
def objs(v): return sorted((W/f"build-{v}-{C}").rglob("gbemu-core.dir/**/*.o"))
def inc(v): return ["-isystem",W/v/"third_party","-I",W/v/"src"]
def t(x): return float(re.search(r"\d+\.\d{6}",sh(x,"time",rom,"10000000").stderr)[0])
for v in V: sh(C,"-std=c++23","-O3","-DNDEBUG",*inc(v),"-c",H,"-o",out/f"h-{v}.o")
exe={}
for k in range(10):
    for v in V:
        o=objs(v); random.Random(k).shuffle(o); exe[v,k]=out/f"{v}-{k}"; sh(C,out/f"h-{v}.o",*o,"-o",exe[v,k])
r=collections.defaultdict(list)
for i in range(7):
    ks=list(exe); random.Random(100+i).shuffle(ks)
    for k in ks: r[k].append(t(exe[k]))
for v in V:
    m=[statistics.median(r[v,k]) for k in range(10)]
    print(f"{v:7} 10 link orders, medians: {' '.join(f'{x:.3f}' for x in m)} | median {statistics.median(m):.3f} min {min(m):.3f} max {max(m):.3f}")
# 3. functions aligned to 64 bytes
al={}
for v in V:
    src=[p for p in (W/v/"src").rglob("*.cc")]; al[v]=out/f"{v}-al64"
    sh(C,"-std=c++23","-O3","-DNDEBUG","-w","-falign-functions=64",*inc(v),H,*src,"-o",al[v])
q={v:[] for v in V}
for i in range(11):
    for v in (V if i%2 else V[::-1]): q[v].append(t(al[v]))
for v in V: print(f"{v:7} -falign-functions=64: median {statistics.median(q[v]):.3f} min {min(q[v]):.3f} max {max(q[v]):.3f}")
print("load",os.getloadavg())
