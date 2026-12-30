#ifndef YK_EFFECTPP_EFFECT_HPP
#define YK_EFFECTPP_EFFECT_HPP

#include <yk/effectpp/detail/type_list.hpp>

#include <concepts>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>

namespace yk::effectpp {

template<class... Ops>
struct operation_list {};

namespace detail {

template<class H, class Ops>
inline constexpr bool handles_all_v = false;

template<class H, class... Ops>
inline constexpr bool handles_all_v<H, operation_list<Ops...>> = (std::is_invocable_r_v<typename Ops::result_type, H&, Ops> && ...);

}  // namespace detail

template<class H, class E>
concept handler_for = std::move_constructible<H> && requires { typename E::operations; } && detail::handles_all_v<H, typename E::operations>;

namespace detail {

template<class Ops, class Op>
inline constexpr bool has_operation_v = false;

template<class... Ops, class Op>
inline constexpr bool has_operation_v<operation_list<Ops...>, Op> = is_in_v<Op, Ops...>;

template<class E, class Op>
concept provides = requires { typename E::operations; } && has_operation_v<typename E::operations, Op>;

template<class Op, class... Effs>
struct effect_of {};

template<class Op, class E, class... Effs>
struct effect_of<Op, E, Effs...> : effect_of<Op, Effs...> {};

template<class Op, class E, class... Effs>
  requires provides<E, Op>
struct effect_of<Op, E, Effs...> {
  using type = E;
};

template<class Op>
using clause_pointer = typename Op::result_type (*)(void*, Op&&);

template<class Ops>
class clause_table;

template<class... Ops>
class clause_table<operation_list<Ops...>> {
public:
  template<class H>
  explicit clause_table(H& handler) noexcept
      : handler_(std::addressof(handler)), clauses_{[](void* const erased, Ops&& operation) -> typename Ops::result_type {
          return std::invoke_r<typename Ops::result_type>(*static_cast<H*>(erased), std::move(operation));
        }...}
  {
  }

  template<class Op>
  typename Op::result_type perform(std::type_identity_t<Op>&& operation) const
  {
    return std::get<clause_pointer<Op>>(clauses_)(handler_, std::move(operation));
  }

private:
  void* handler_;
  std::tuple<clause_pointer<Ops>...> clauses_;
};

// Must stay a class of its own: a row entry that declares no operations still needs evidence<E> const* to be a valid type.
template<class E>
class evidence : public clause_table<typename E::operations> {
public:
  using clause_table<typename E::operations>::clause_table;
};

}  // namespace detail

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_EFFECT_HPP
