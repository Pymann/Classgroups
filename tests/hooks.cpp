// Phase 2 over the whole tree: every port is bound before the first on_wired()
// hook runs, in whatever order the subgroups are declared.
#include "classgroup.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
using namespace cg::literals;

#define CHECK(c) \
    do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static std::vector<std::string> trace;

// --- a hook reaches a port of a sibling subgroup through the parent ----------
struct Interface {
    virtual int read() = 0;
    virtual ~Interface() = default;
};
struct ParentBase : virtual Interface {};
struct Data { int n = 7; };
struct Leaf { int n = 0; };

template <class Self> struct AHook {
    void on_wired() {
        cg::self(this).n = cg::self(this).see("parent"_i).read();
        trace.push_back("a.leaf");
    }
};
struct ASpec {
    using ports = cg::ports<cg::port<"parent", Interface>>;
    using instances =
        cg::instances<cg::instance<"leaf", Leaf, cg::sees<"parent">, cg::methods<AHook>>>;
};
template <class Self> struct BRead {
    int read() { return cg::self(this).see("data"_i).n; }
    void on_wired() { trace.push_back("b.leaf"); }
};
struct BSpec {
    using ports = cg::ports<cg::port<"data", Data>>;
    using instances =
        cg::instances<cg::instance<"leaf", Leaf, cg::sees<"data">, cg::methods<BRead>>>;
};
template <class Self> struct ParentRead : virtual Interface {
    int read() override { return cg::self(this).see("b.leaf"_i).read(); }
};
template <class Self> struct DataHook {
    void on_wired() { trace.push_back("data"); }
};
struct RootAB {
    using instances = cg::instances<
        cg::instance<"parent", ParentBase, cg::sees<"b.leaf">, cg::methods<ParentRead>>,
        cg::instance<"data", Data, cg::methods<DataHook>>>;
    using subgroups = cg::subgroups<cg::subgroup<"a", ASpec, cg::bind<"parent", "parent">>,
                                    cg::subgroup<"b", BSpec, cg::bind<"data", "data">>>;
};
struct RootBA {
    using instances = RootAB::instances;
    using subgroups = cg::subgroups<cg::subgroup<"b", BSpec, cg::bind<"data", "data">>,
                                    cg::subgroup<"a", ASpec, cg::bind<"parent", "parent">>>;
};

// --- hooks in nested subgroups without ports, and ports two levels down ------
template <class Self> struct Note {
    void on_wired() { trace.push_back(cg::self(this).name); }
};
struct Named { std::string name; };
struct DeepParams { std::string deep = "deep"; std::string mid = "mid"; std::string top = "top"; };
struct DeepSpec {
    using params = DeepParams;
    using instances = cg::instances<
        cg::instance<"x", Named, cg::construct<&DeepParams::deep>, cg::methods<Note>>>;
};
template <class Self> struct ReadsData {
    void on_wired() { cg::self(this).n = cg::self(this).see("data"_i).n; trace.push_back("user"); }
};
struct PortedSpec {
    using ports = cg::ports<cg::port<"data", Data>>;
    using instances =
        cg::instances<cg::instance<"user", Leaf, cg::sees<"data">, cg::methods<ReadsData>>>;
};
struct MidSpec {
    using params = DeepParams;
    using instances = cg::instances<
        cg::instance<"x", Named, cg::construct<&DeepParams::mid>, cg::methods<Note>>,
        cg::instance<"data", Data>>;
    using subgroups = cg::subgroups<cg::subgroup<"deep", DeepSpec>,
                                    cg::subgroup<"ported", PortedSpec, cg::bind<"data", "data">>>;
};
struct TopSpec {
    using params = DeepParams;
    using instances = cg::instances<
        cg::instance<"x", Named, cg::construct<&DeepParams::top>, cg::methods<Note>>>;
    using subgroups = cg::subgroups<cg::subgroup<"mid", MidSpec>>;
};

// --- a hook that throws: everything built so far is destroyed ---------------
static int alive = 0;
struct Counted {
    Counted() { ++alive; }
    ~Counted() { --alive; }
    Counted(const Counted&) = delete;
};
template <class Self> struct Throws {
    void on_wired() { throw 7; }
};
struct ThrowInner {
    using instances = cg::instances<cg::instance<"c", Counted>,
                                    cg::instance<"t", Counted, cg::methods<Throws>>>;
};
struct ThrowOuter {
    using instances = cg::instances<cg::instance<"c", Counted>>;
    using subgroups = cg::subgroups<cg::subgroup<"inner", ThrowInner>>;
};

int main() {
    {
        cg::group<RootAB> g;
        CHECK(g["a.leaf"_i].n == 7);
        CHECK((trace == std::vector<std::string>{"a.leaf", "b.leaf", "data"}));
    }
    trace.clear();
    {
        cg::group<RootBA> g;
        CHECK(g["a.leaf"_i].n == 7);
        CHECK((trace == std::vector<std::string>{"b.leaf", "a.leaf", "data"}));
    }
    trace.clear();
    {
        cg::group<TopSpec> g;
        CHECK(g["mid.ported.user"_i].n == 7);
        CHECK((trace == std::vector<std::string>{"deep", "user", "mid", "top"}));
    }
    {
        bool caught = false;
        try { cg::group<ThrowOuter> g; } catch (int e) { caught = e == 7; }
        CHECK(caught);
        CHECK(alive == 0);
    }
    std::puts("PASS hooks");
}
