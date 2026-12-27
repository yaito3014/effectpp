#ifndef YK_EFFECTPP_STATE_HPP
#define YK_EFFECTPP_STATE_HPP

#include <yk/effectpp/detail/type_list.hpp>
#include <yk/effectpp/eff.hpp>
#include <yk/effectpp/effect.hpp>

#include <type_traits>
#include <utility>

namespace yk::effectpp {

template<class T, class S>
struct state_result {
  T value;
  S state;
};

template<class S>
struct state_result<void, S> {
  S state;
};

template<class S>
class state {
public:
  struct get {
    using result_type = S;
  };
  struct put {
    using result_type = void;
    S value;
  };
  using operations = operation_list<get, put>;

private:
  class handler {
  public:
    explicit handler(S& value) noexcept : value_(&value) {}

    [[nodiscard]] S operator()(get) const { return *value_; }
    void operator()(put operation) const { *value_ = std::move(operation.value); }

  private:
    S* value_;
  };

public:
  template<class T, class... Effs>
    requires detail::is_in_v<state, Effs...>
  static detail::eff_impl<state_result<T, S>, detail::type_list_remove_t<detail::type_list<Effs...>, state>> run(
      detail::eff_impl<T, detail::type_list<Effs...>> computation, S initial
  )
  {
    if constexpr (std::is_void_v<T>) {
      co_await handle<state>(std::move(computation), handler{initial});
      co_return state_result<T, S>{std::move(initial)};
    } else {
      T value = co_await handle<state>(std::move(computation), handler{initial});
      co_return state_result<T, S>{std::move(value), std::move(initial)};
    }
  }
};

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_STATE_HPP
