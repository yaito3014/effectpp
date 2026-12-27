#ifndef YK_EFFECTPP_EFFECT_HPP
#define YK_EFFECTPP_EFFECT_HPP

#include <yk/effectpp/detail/type_list.hpp>
#include <yk/effectpp/resumption.hpp>

#include <coroutine>
#include <tuple>
#include <type_traits>
#include <utility>

namespace yk::effectpp {

template<class... Ops>
struct operation_list {};

template<class... Effs>
struct effect_list {};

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

template<class H, class Op>
concept direct_clause = std::is_invocable_r_v<typename Op::result_type, H&, Op>;

template<class H, class Op, class C>
concept resumption_clause = std::is_invocable_r_v<C, H&, Op, resumption<typename Op::result_type, C>>;

template<class H, class Ops, class C>
inline constexpr bool has_resumption_clause_v = false;

template<class H, class... Ops, class C>
inline constexpr bool has_resumption_clause_v<H, operation_list<Ops...>, C> = (resumption_clause<H, Ops, C> || ...);

// What a suspended perform site waits for: a value put in the slot by a resumption, or the result of an awaited clause.
template<class R>
struct suspension {
  suspension() = default;
  suspension(suspension const&) = delete;
  suspension& operator=(suspension const&) = delete;
  ~suspension()
  {
    if (clause) clause.destroy();
  }

  [[no_unique_address]] result_slot<R> slot;
  std::coroutine_handle<> clause;
  R (*take)(std::coroutine_handle<>) = nullptr;
};

// Exactly one of the two pointers is set.
template<class Op>
struct clause {
  typename Op::result_type (*direct)(void*, Op&&);
  std::coroutine_handle<> (*suspend)(void*, Op&, suspension<typename Op::result_type>&, std::coroutine_handle<>);
};

template<class Ops>
class clause_table;

template<class... Ops>
class clause_table<operation_list<Ops...>> {
public:
  explicit clause_table(void* const context, clause<Ops> const&... clauses) noexcept : context_(context), clauses_{clauses...} {}

  template<class Op>
  [[nodiscard]] bool suspends() const noexcept
  {
    return std::get<clause<Op>>(clauses_).suspend != nullptr;
  }

  template<class Op>
  typename Op::result_type perform(std::type_identity_t<Op>&& operation) const
  {
    return std::get<clause<Op>>(clauses_).direct(context_, std::move(operation));
  }

  template<class Op>
  [[nodiscard]] std::coroutine_handle<> suspend(
      std::type_identity_t<Op>& operation, suspension<typename Op::result_type>& state, std::coroutine_handle<> const performer
  ) const
  {
    return std::get<clause<Op>>(clauses_).suspend(context_, operation, state, performer);
  }

private:
  void* context_;
  std::tuple<clause<Ops>...> clauses_;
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
