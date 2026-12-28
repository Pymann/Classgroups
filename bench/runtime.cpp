// One subsystem, wired in five ways.  The services and the work are the same in all.
//   group    class group
//   hand     by hand, one pointer per edge
//   owner    by hand, one pointer per object to the enclosing struct: the layout and
//            the access path of the class group, without the templates
//   inplace  abstract interfaces, objects in one struct: the price of virtual calls
//   virtual  abstract interfaces, each object allocated on its own: what constructor
//            injection typically produces
//   engine -> cache -> store,  engine -> queue -> engine (a cycle)
#include "classgroup.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace cg::literals;
using u64 = std::uint64_t;

struct Store  { u64 reads = 0;  u64 load(u64 k) { ++reads; return k * 0x9E3779B97F4A7C15ull; } };
struct Cache  { u64 key[64]{}, val[64]{}; };
struct Queue  { u64 item[8]{}; unsigned n = 0; };
struct Engine { u64 acc = 1; void absorb(u64 v) { acc = (acc ^ v) * 0x100000001B3ull; } };

// The coordination code, written once.  `store`, `cache`, ... are the ways to a sibling.
template <class C, class S> inline u64 lookup(C& c, S&& store, u64 k) {
    const auto i = k & 63;
    if (c.key[i] != k) { c.key[i] = k; c.val[i] = store().load(k); }
    return c.val[i];
}
template <class Q, class E> inline void push(Q& q, E&& engine, u64 v) {
    q.item[q.n++] = v;
    if (q.n == 8) { while (q.n) engine().absorb(q.item[--q.n]); }
}

// --- 1. class group
template <class Self> struct CacheM  { u64 lookup(u64 k) { auto& s = cg::self(this); return ::lookup(s, [&]() -> auto& { return s.see("store"_i); }, k); } };
template <class Self> struct QueueM  { void push(u64 v)  { auto& s = cg::self(this); ::push(s, [&]() -> auto& { return s.see("engine"_i); }, v); } };
template <class Self> struct EngineM { void step(u64 k)  { auto& s = cg::self(this); s.see("queue"_i).push(s.see("cache"_i).lookup(k)); } };
struct Spec {
    using instances = cg::instances<
        cg::instance<"store", Store>,
        cg::instance<"cache", Cache, cg::sees<"store">, cg::methods<CacheM>>,
        cg::instance<"queue", Queue, cg::sees<"engine">, cg::methods<QueueM>>,
        cg::instance<"engine", Engine, cg::sees<"cache", "queue">, cg::methods<EngineM>>>;
};
using Group = cg::group<Spec>;

// --- 2. by hand: one pointer per edge
struct HEngine;
struct HCache : Cache { Store* store = nullptr; u64 lookup(u64 k) { return ::lookup(*this, [&]() -> auto& { return *store; }, k); } };
struct HQueue : Queue { HEngine* engine = nullptr; void push(u64 v); };
struct HEngine : Engine { HCache* cache = nullptr; HQueue* queue = nullptr; void step(u64 k) { queue->push(cache->lookup(k)); } };
inline void HQueue::push(u64 v) { ::push(*this, [&]() -> auto& { return *engine; }, v); }
struct Hand {
    Store store; HCache cache; HQueue queue; HEngine engine;
    Hand() { cache.store = &store; queue.engine = &engine; engine.cache = &cache; engine.queue = &queue; }
    Hand(const Hand&) = delete;
};

// --- 3. by hand: one pointer per object to the owner, siblings at constant offsets
struct Owner;
struct OCache  : Cache  { Owner* own = nullptr; inline u64 lookup(u64 k); };
struct OQueue  : Queue  { Owner* own = nullptr; inline void push(u64 v); };
struct OEngine : Engine { Owner* own = nullptr; inline void step(u64 k); };
struct Owner {
    Store store; OCache cache; OQueue queue; OEngine engine;
    Owner() { cache.own = this; queue.own = this; engine.own = this; }
    Owner(const Owner&) = delete;
};
inline u64 OCache::lookup(u64 k) { return ::lookup(*this, [&]() -> auto& { return own->store; }, k); }
inline void OQueue::push(u64 v)  { ::push(*this, [&]() -> auto& { return own->engine; }, v); }
inline void OEngine::step(u64 k) { own->queue.push(own->cache.lookup(k)); }

// --- 4./5. injected interfaces
struct IStore  { virtual u64 load(u64) = 0; virtual ~IStore() = default; };
struct ICache  { virtual u64 lookup(u64) = 0; virtual ~ICache() = default; };
struct IQueue  { virtual void push(u64) = 0; virtual ~IQueue() = default; };
struct IEngine { virtual void absorb(u64) = 0; virtual void step(u64) = 0; virtual ~IEngine() = default; };
struct VStore  : IStore { Store s; u64 load(u64 k) override { return s.load(k); } };
struct VCache  : ICache { Cache c; IStore* store; explicit VCache(IStore* s) : store(s) {} u64 lookup(u64 k) override { return ::lookup(c, [&]() -> auto& { return *store; }, k); } };
struct VQueue  : IQueue { Queue q; IEngine* engine = nullptr; void push(u64 v) override { ::push(q, [&]() -> auto& { return *engine; }, v); } };
struct VEngine : IEngine { Engine e; ICache* cache; IQueue* queue; VEngine(ICache* c, IQueue* q) : cache(c), queue(q) {}
    void absorb(u64 v) override { e.absorb(v); } void step(u64 k) override { queue->push(cache->lookup(k)); } };
struct Virtual {
    std::unique_ptr<VStore> store = std::make_unique<VStore>();
    std::unique_ptr<VCache> cache = std::make_unique<VCache>(store.get());
    std::unique_ptr<VQueue> queue = std::make_unique<VQueue>();
    std::unique_ptr<VEngine> engine = std::make_unique<VEngine>(cache.get(), queue.get());
    Virtual() { queue->engine = engine.get(); }
};

struct InPlace {   // the same objects without separate allocations
    VStore store; VCache cache{&store}; VQueue queue; VEngine engine{&cache, &queue};
    InPlace() { queue.engine = &engine; }
    InPlace(const InPlace&) = delete;
};

// What a node costs beyond its class.
struct Tag { virtual u64 tag() = 0; virtual ~Tag() = default; };
struct TagBase : virtual Tag {};
template <class Self> struct TagM : virtual Tag { u64 tag() override { return 1; } };
struct SizeSpec {
    using instances = cg::instances<
        cg::instance<"plain", Engine>,
        cg::instance<"edged", Engine, cg::sees<"plain">>,
        cg::instance<"poly", TagBase, cg::sees<"plain">, cg::methods<TagM>>>;
};
struct PortedSpec {
    using ports = cg::ports<cg::port<"dep", Engine>>;
    using instances = cg::instances<cg::instance<"user", Engine, cg::sees<"dep">>>;
};
struct PortlessSpec {
    using instances = cg::instances<cg::instance<"user", Engine>>;
};

// The optimizer must not see how the objects were built.
template <class T> [[gnu::noinline]] T* hide(T* p) { asm volatile("" : "+r"(p) : : "memory"); return p; }

[[gnu::noinline]] void run_group(Group& g, u64 n)     { for (u64 i = 0; i < n; ++i) g["engine"_i].step(i * 7 & 127); }
[[gnu::noinline]] void run_hand(Hand& h, u64 n)       { for (u64 i = 0; i < n; ++i) h.engine.step(i * 7 & 127); }
[[gnu::noinline]] void run_owner(Owner& o, u64 n)     { for (u64 i = 0; i < n; ++i) o.engine.step(i * 7 & 127); }
[[gnu::noinline]] void run_virtual(IEngine& e, u64 n) { for (u64 i = 0; i < n; ++i) e.step(i * 7 & 127); }

template <class F> double ns(F f, u64 n) {
    const auto a = std::chrono::steady_clock::now(); f();
    return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - a).count() / double(n);
}

// bench                  medians of 31 rounds
// bench --raw            the same, and every sample as "raw <variant> <round> <ns>"
// bench <variant> <n>    one variant only, for instruction counts (valgrind --tool=callgrind)
int main(int argc, char** argv) {
    auto g = std::make_unique<Group>(); auto h = std::make_unique<Hand>(); auto o = std::make_unique<Owner>();
    auto p = std::make_unique<InPlace>(); auto v = std::make_unique<Virtual>();
    Group* gp = hide(g.get()); Hand* hp = hide(h.get()); Owner* op = hide(o.get());
    IEngine* pp = hide<IEngine>(&p->engine); IEngine* vp = hide<IEngine>(v->engine.get());
    constexpr int kinds = 5;
    const char* name[kinds] = {"group", "hand", "owner", "inplace", "virtual"};
    const auto run = [&](int k, u64 n) {
        switch (k) {
            case 0: run_group(*gp, n); break;
            case 1: run_hand(*hp, n); break;
            case 2: run_owner(*op, n); break;
            case 3: run_virtual(*pp, n); break;
            default: run_virtual(*vp, n); break;
        }
    };
    if (argc > 2) {
        const u64 n = std::strtoull(argv[2], nullptr, 10);
        for (int k = 0; k < kinds; ++k) if (!std::strcmp(argv[1], name[k])) run(k, n);
        return 0;
    }
    const bool raw = argc > 1 && !std::strcmp(argv[1], "--raw");
    constexpr u64 n = 20'000'000; constexpr int reps = 31;
    std::vector<double> t[kinds];
    for (int r = 0; r < reps; ++r)          // interleaved, so drift hits all variants;
        for (int j = 0; j < kinds; ++j) {   // the first variant rotates from round to round
            const int k = (j + r) % kinds;
            t[k].push_back(ns([&] { run(k, n); }, n));
            if (raw) std::printf("raw %s %d %.4f\n", name[k], r, t[k].back());
        }
    const u64 acc = (*gp)["engine"_i].acc;
    if (acc != hp->engine.acc || acc != op->engine.acc || acc != p->engine.e.acc || acc != v->engine->e.acc) {
        std::puts("results differ"); return 1;
    }
    for (int k = 0; k < kinds; ++k) {
        std::sort(t[k].begin(), t[k].end());
        std::printf("%-8s median %.3f ns  p10 %.3f  p90 %.3f\n", name[k], t[k][reps / 2], t[k][reps / 10], t[k][reps - 1 - reps / 10]);
    }
    std::printf("bytes: group %zu, hand %zu, owner %zu, inplace %zu, services alone %zu\n", sizeof(Group), sizeof(Hand),
                sizeof(Owner), sizeof(InPlace), sizeof(Store) + sizeof(Cache) + sizeof(Queue) + sizeof(Engine));
    std::printf("node bytes: class %zu, no edge %zu, with edges %zu; interface class %zu, with interface mixin %zu\n",
                sizeof(Engine), sizeof(cg::node<SizeSpec, "plain">), sizeof(cg::node<SizeSpec, "edged">),
                sizeof(TagBase), sizeof(cg::node<SizeSpec, "poly">));
    std::printf("subgroup bytes: without port %zu, with one port %zu\n", sizeof(cg::group<PortlessSpec>),
                sizeof(cg::group<PortedSpec>));
}
