#include "classgroup_core.hpp"
#include <cstdio>
#include <string>
using namespace cg::literals;
struct CombatLog { int count = 0; void note(int n) { count += n; } };
struct DamageResolver { int base; std::string dir; DamageResolver(int b, const std::string& d) : base(b), dir(d) {} int raw() const { return base; } };
struct Ping { int v = 100; }; 
template <class Self> struct Apply {
    int apply(int amount) { auto& s = cg::self(this); int d = s.raw() + amount; s.see("log"_i).note(d); return d; }
    void on_wired() { cg::self(this).see("log"_i).note(1000); }
};
template <class Self> struct PingM { int cross() { return cg::self(this).see("pong"_i).v + 1; } };
template <class Self> struct PongM { int cross() { return cg::self(this).see("ping"_i).cross() + 10; } };
struct Spec {
    struct params { std::string dir; };
    using instances = cg::instances<
        cg::instance<"log", CombatLog>,
        cg::instance<"resolver", DamageResolver, cg::sees<"log">, cg::methods<Apply>, cg::construct<5, &params::dir>>,
        cg::instance<"ping", Ping, cg::sees<"pong">, cg::methods<PingM>>,
        cg::instance<"pong", Ping, cg::methods<PongM>, cg::sees<"ping">>>;
};
int main() {
    cg::group<Spec> g({"/db"});
    if (g["resolver"_i].apply(3) != 8 || g["log"_i].count != 1008 || g["resolver"_i].dir != "/db") return 1;
    if (g["pong"_i].cross() != 111) return 2;
#ifdef BAD1
    g["resolver"_i].see("log"_i);
#endif
    std::puts("PASS core");
}
