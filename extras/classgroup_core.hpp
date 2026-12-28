// classgroup_core.hpp - the core of class groups: instances, sees, methods,
// constructor arguments and on_wired.  No subgroups, ports, exports or contracts.
#ifndef CLASSGROUP_CORE_HPP
#define CLASSGROUP_CORE_HPP

#include <array>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cg {

template <std::size_t N>
struct fixed_string {
    char data[N]{};
    constexpr fixed_string(const char (&text)[N]) {
        for (std::size_t i = 0; i < N; ++i) data[i] = text[i];
    }
    constexpr std::string_view view() const { return {data, N - 1}; }
};
template <fixed_string S> struct name_t {};
inline namespace literals {
template <fixed_string S> consteval name_t<S> operator""_i() { return {}; }
}

template <fixed_string... Targets> struct sees {};
template <auto... Args> struct construct {};
template <template <class> class... Mixins> struct methods {};
template <fixed_string Name, class Base, class... Options> struct instance {};
template <class... Instances> struct instances {};
struct no_params {};

template <class Spec> class group;
template <class Spec, fixed_string Name> class node;

namespace detail {

inline constexpr std::size_t npos = static_cast<std::size_t>(-1);
template <std::size_t N>
constexpr std::size_t find(const std::array<std::string_view, N>& names, std::string_view name) {
    for (std::size_t i = 0; i < N; ++i)
        if (names[i] == name) return i;
    return npos;
}

// The option of one kind among the options of an instance, or the empty one.
template <class Default, class... Os> struct option { using type = Default; };
template <class D, class O, class... Os> struct option<D, O, Os...> : option<D, Os...> {};
template <fixed_string... T, class... Os>
struct option<sees<>, sees<T...>, Os...> { using type = sees<T...>; };
template <auto... A, class... Os>
struct option<construct<>, construct<A...>, Os...> { using type = construct<A...>; };
template <template <class> class... M, class... Os>
struct option<methods<>, methods<M...>, Os...> { using type = methods<M...>; };

template <class Sees> inline constexpr std::array<std::string_view, 0> names_of{};
template <fixed_string... T>
inline constexpr std::array<std::string_view, sizeof...(T)> names_of<sees<T...>>{T.view()...};

template <class Instance> struct entry;
template <fixed_string Name, class Base, class... Os>
struct entry<instance<Name, Base, Os...>> {
    static constexpr auto name = Name;
    using base = Base;
    static constexpr auto edges = names_of<typename option<sees<>, Os...>::type>;
    using construct_t = typename option<construct<>, Os...>::type;
    using methods_t = typename option<methods<>, Os...>::type;
};

template <class Instances> struct list;
template <class... Is>
struct list<instances<Is...>> {
    static constexpr std::size_t size = sizeof...(Is);
    static constexpr std::array<std::string_view, size> names{entry<Is>::name.view()...};
    template <std::size_t I> using at = entry<std::tuple_element_t<I, std::tuple<Is...>>>;
    // Every edge names another instance of the group, and names are unique.
    static constexpr bool valid = [] {
        bool ok = true;
        std::size_t i = 0;
        ([&] {
            for (auto e : entry<Is>::edges) ok = ok && find(names, e) != npos && e != names[i];
            for (std::size_t j = 0; j < i; ++j) ok = ok && names[j] != names[i];
            ++i;
        }(), ...);
        return ok;
    }();
};
template <class Spec> using model = list<typename Spec::instances>;
template <class Spec, fixed_string Name>
using entry_of = typename model<Spec>::template at<find(model<Spec>::names, Name.view())>;
template <class Spec> struct params_of { using type = no_params; };
template <class Spec> requires requires { typename Spec::params; }
struct params_of<Spec> { using type = typename Spec::params; };

template <auto A, class P>
constexpr decltype(auto) argument(const P& params) {
    if constexpr (std::is_member_object_pointer_v<decltype(A)>) return (params.*A);
    else return A;
}

template <class Node, class Base, class Methods> struct node_base;
template <class Node, class Base, template <class> class... M>
struct node_base<Node, Base, methods<M...>> : Base, M<Node>... {
    static_assert((... && std::is_empty_v<M<Node>>), "classgroup: a mixin must not have state");
    template <class P, auto... A>
    node_base(const P& params, construct<A...>) : Base(argument<A>(params)...) {}
    using friends = std::tuple<M<Node>...>;
};
template <std::size_t I, class Tuple> struct element_or_void { using type = void; };
template <std::size_t I, class... T> requires(I < sizeof...(T))
struct element_or_void<I, std::tuple<T...>> { using type = std::tuple_element_t<I, std::tuple<T...>>; };

template <class Spec, std::size_t I>
struct leaf {
    node<Spec, model<Spec>::template at<I>::name> value;
    leaf(group<Spec>* owner, const typename params_of<Spec>::type& p) : value(owner, p) {}
};
template <class Spec, class Seq> struct store;
template <class Spec, std::size_t... I>
struct store<Spec, std::index_sequence<I...>> : leaf<Spec, I>... {
    store(group<Spec>* owner, const typename params_of<Spec>::type& p) : leaf<Spec, I>(owner, p)... {}
};

}  // namespace detail

/// One instance: its class, its coordination methods and a pointer to its group.
template <class Spec, fixed_string Name>
class node : public detail::node_base<node<Spec, Name>, typename detail::entry_of<Spec, Name>::base,
                                      typename detail::entry_of<Spec, Name>::methods_t> {
    using entry = detail::entry_of<Spec, Name>;
    using friends = typename node::node_base::friends;
    friend struct detail::leaf<Spec, detail::find(detail::model<Spec>::names, Name.view())>;
    friend typename detail::element_or_void<0, friends>::type;   // only its own methods
    friend typename detail::element_or_void<1, friends>::type;   // may follow its edges
    friend typename detail::element_or_void<2, friends>::type;
    friend typename detail::element_or_void<3, friends>::type;

    node(group<Spec>* owner, const typename detail::params_of<Spec>::type& params)
        : node::node_base(params, typename entry::construct_t{}), owner_(owner) {}

    template <fixed_string Target>
    auto& see(name_t<Target>) const noexcept {
        static_assert(detail::find(entry::edges, Target.view()) != detail::npos,
                      "classgroup: this instance does not declare a `sees` edge to Target");
        return (*owner_)[name_t<Target>{}];
    }
    group<Spec>* owner_;

public:
    node(const node&) = delete;
};

/// Inside a mixin: the full instance.
template <template <class> class Mixin, class Self>
constexpr Self& self(Mixin<Self>* mixin) noexcept { return static_cast<Self&>(*mixin); }

/// The container: owns every instance by value.  Edges are types, so there is nothing to wire.
template <class Spec>
class group : detail::store<Spec, std::make_index_sequence<detail::model<Spec>::size>> {
    using model = detail::model<Spec>;
    static_assert(model::valid, "classgroup: a `sees` target is unknown or the instance itself, "
                                "or two instances have the same name");
    template <std::size_t... I>
    void hooks(std::index_sequence<I...>) { (hook(static_cast<detail::leaf<Spec, I>&>(*this).value), ...); }
    template <class Node>
    static void hook(Node& n) { if constexpr (requires { n.on_wired(); }) n.on_wired(); }

public:
    using params = typename detail::params_of<Spec>::type;
    explicit group(const params& p = params{}) : group::store(this, p) {
        hooks(std::make_index_sequence<model::size>{});
    }
    group(const group&) = delete;

    template <fixed_string Name>
    auto& operator[](name_t<Name>) noexcept {
        constexpr std::size_t i = detail::find(model::names, Name.view());
        static_assert(i != detail::npos, "classgroup: no such instance");
        return static_cast<detail::leaf<Spec, i>&>(*this).value;
    }
};

}  // namespace cg
#endif
