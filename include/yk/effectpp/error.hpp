#ifndef YK_EFFECTPP_ERROR_HPP
#define YK_EFFECTPP_ERROR_HPP

#include <yk/effectpp/detail/type_list.hpp>
#include <yk/effectpp/eff.hpp>
#include <yk/effectpp/effect.hpp>
#include <yk/effectpp/resumption.hpp>

#include <expected>
#include <utility>

namespace yk::effectpp {

template<class E>
class error {
public:
  struct raise {
    using result_type = void;
    E value;
  };
  using operations = operation_list<raise>;

private:
  class handler {
  public:
    template<class T>
    [[nodiscard]] std::expected<T, E> on_return(T value) const
    {
      return std::expected<T, E>{std::in_place, std::move(value)};
    }
    [[nodiscard]] std::expected<void, E> on_return() const { return {}; }

    template<class C>
    C operator()(raise operation, resumption<void, C>) const
    {
      co_return std::unexpected<E>{std::move(operation.value)};
    }
  };

public:
  template<class T, class... Effs>
    requires detail::is_in_v<error, Effs...>
  static detail::eff_impl<std::expected<T, E>, detail::type_list_remove_t<detail::type_list<Effs...>, error>> run(
      detail::eff_impl<T, detail::type_list<Effs...>> computation
  )
  {
    return handle<error>(std::move(computation), handler{});
  }
};

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_ERROR_HPP
