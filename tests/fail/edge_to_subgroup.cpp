// EXPECT: an edge cannot name a whole subgroup
// An edge that ends at a subgroup would hand out every instance the subgroup
// exports, and the architecture rules would not see any of them.
#include "classgroup.hpp"
struct Value { int n = 7; };
struct Inner {
    using instances = cg::instances<cg::instance<"value", Value>>;
};
struct Outer {
    using instances = cg::instances<>;
    using subgroups = cg::subgroups<cg::subgroup<"inner", Inner>>;
};
struct Spec {
    using instances = cg::instances<cg::instance<"reader", Value, cg::sees<"outer.inner">>>;
    using subgroups = cg::subgroups<cg::subgroup<"outer", Outer>>;
};
cg::group<Spec> g;
