#ifndef YK_EFFECTPP_EFF_HPP
#define YK_EFFECTPP_EFF_HPP

#include <yk/effectpp/detail/type_list.hpp>
#include <yk/effectpp/effect.hpp>

#include <concepts>
#include <coroutine>
#include <exception>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace yk::effectpp {

namespace detail {

template<class T, class EffSet>
class eff_impl;

}  // namespace detail

template<class T, class... Effs>
using eff = detail::eff_impl<T, detail::type_set<Effs...>>;

template<class T>
T run(detail::eff_impl<T, detail::type_list<>> computation);

namespace detail {

template<class T>
class promise_result {
public:
  template<class U = T>
    requires std::constructible_from<T, U>
  void return_value(U&& value)
  {
    result_.template emplace<1>(std::forward<U>(value));
  }

  void unhandled_exception() noexcept { result_.template emplace<2>(std::current_exception()); }

  [[nodiscard]] T take()
  {
    if (auto const* const exception = std::get_if<2>(&result_)) std::rethrow_exception(*exception);
    return std::move(std::get<1>(result_));
  }

private:
  std::variant<std::monostate, T, std::exception_ptr> result_;
};

template<>
class promise_result<void> {
public:
  void return_void() const noexcept {}

  void unhandled_exception() noexcept { exception_ = std::current_exception(); }

  void take() const
  {
    if (exception_) std::rethrow_exception(exception_);
  }

private:
  std::exception_ptr exception_;
};

template<class E, class Op>
class perform_awaiter {
public:
  perform_awaiter(evidence<E> const& handler, Op&& operation) noexcept(std::is_nothrow_move_constructible_v<Op>)
      : handler_(&handler), operation_(std::move(operation))
  {
  }

  [[nodiscard]] bool await_ready() const noexcept { return true; }
  void await_suspend(std::coroutine_handle<>) const noexcept {}
  typename Op::result_type await_resume() { return handler_->template perform<Op>(std::move(operation_)); }

private:
  evidence<E> const* handler_;
  Op operation_;
};

template<class E, class T, class EffSet>
struct handled {
  eff_impl<T, EffSet> computation;
  evidence<E> const* handler;
};

template<class T, class... Effs>
class [[nodiscard]] eff_impl<T, type_list<Effs...>> {
  class awaiter;

public:
  class promise_type : public promise_result<T> {
    struct final_awaiter {
      [[nodiscard]] bool await_ready() const noexcept { return false; }
      [[nodiscard]] std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> finished) const noexcept
      {
        return finished.promise().continuation_;
      }
      void await_resume() const noexcept {}
    };

  public:
    [[nodiscard]] eff_impl get_return_object() noexcept { return eff_impl{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    [[nodiscard]] std::suspend_always initial_suspend() const noexcept { return {}; }
    [[nodiscard]] final_awaiter final_suspend() const noexcept { return {}; }

    template<class U, class... Subs>
      requires (is_in_v<Subs, Effs...> && ...)
    [[nodiscard]] auto await_transform(eff_impl<U, type_list<Subs...>>&& sub) const noexcept
    {
      (sub.bind(std::get<evidence<Subs> const*>(evidence_)), ...);
      return typename eff_impl<U, type_list<Subs...>>::awaiter{std::move(sub)};
    }

    template<class E, class U, class... Subs>
      requires ((std::same_as<Subs, E> || is_in_v<Subs, Effs...>) && ...)
    [[nodiscard]] auto await_transform(handled<E, U, type_list<Subs...>>&& request) const noexcept
    {
      (request.computation.bind(this->template evidence_or<Subs>(request.handler)), ...);
      return typename eff_impl<U, type_list<Subs...>>::awaiter{std::move(request.computation)};
    }

    template<class Op>
      requires requires { typename effect_of<Op, Effs...>::type; }
    [[nodiscard]] auto yield_value(Op operation) const noexcept(std::is_nothrow_move_constructible_v<Op>)
    {
      using effect = typename effect_of<Op, Effs...>::type;
      return perform_awaiter<effect, Op>{*std::get<evidence<effect> const*>(evidence_), std::move(operation)};
    }

  private:
    friend eff_impl;

    template<class Sub, class E>
    [[nodiscard]] evidence<Sub> const* evidence_or(evidence<E> const* const handler) const noexcept
    {
      if constexpr (std::same_as<Sub, E>) {
        return handler;
      } else {
        return std::get<evidence<Sub> const*>(evidence_);
      }
    }

    std::coroutine_handle<> continuation_ = std::noop_coroutine();
    std::tuple<evidence<Effs> const*...> evidence_{};
  };

  eff_impl(eff_impl&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}
  eff_impl(eff_impl const&) = delete;

  eff_impl& operator=(eff_impl&& other) noexcept
  {
    eff_impl moved{std::move(other)};
    std::swap(handle_, moved.handle_);
    return *this;
  }
  eff_impl& operator=(eff_impl const&) = delete;

  ~eff_impl()
  {
    if (handle_) handle_.destroy();
  }

private:
  template<class, class>
  friend class eff_impl;

  template<class U>
  friend U yk::effectpp::run(detail::eff_impl<U, detail::type_list<>> computation);

  class awaiter {
  public:
    explicit awaiter(eff_impl&& sub) noexcept : sub_(std::move(sub)) {}

    [[nodiscard]] bool await_ready() const noexcept { return false; }

    [[nodiscard]] std::coroutine_handle<> await_suspend(std::coroutine_handle<> awaiting) const noexcept
    {
      sub_.handle_.promise().continuation_ = awaiting;
      return sub_.handle_;
    }

    T await_resume() const { return sub_.handle_.promise().take(); }

  private:
    eff_impl sub_;
  };

  explicit eff_impl(std::coroutine_handle<promise_type> handle) noexcept : handle_(handle) {}

  template<class E>
  void bind(evidence<E> const* const handler) const noexcept
  {
    std::get<evidence<E> const*>(handle_.promise().evidence_) = handler;
  }

  std::coroutine_handle<promise_type> handle_;
};

// Must reach the coroutine as one parameter: separate parameter copies are destroyed in an unspecified order, and the
// computation has to be destroyed before its handler.
template<class H, class Body>
struct installation {
  H handler;
  Body computation;
};

template<class E, class H, class T, class... Effs>
eff_impl<T, type_list_remove_t<type_list<Effs...>, E>> handle_installed(installation<H, eff_impl<T, type_list<Effs...>>> installed)
{
  evidence<E> const clauses{installed.handler};
  co_return co_await handled<E, T, type_list<Effs...>>{std::move(installed.computation), &clauses};
}

}  // namespace detail

template<class T>
T run(detail::eff_impl<T, detail::type_list<>> computation)
{
  computation.handle_.resume();
  return computation.handle_.promise().take();
}

template<class E, class T, class... Effs, handler_for<E> H>
  requires detail::is_in_v<E, Effs...>
detail::eff_impl<T, detail::type_list_remove_t<detail::type_list<Effs...>, E>> handle(detail::eff_impl<T, detail::type_list<Effs...>> computation, H handler)
{
  return detail::handle_installed<E>(detail::installation<H, detail::eff_impl<T, detail::type_list<Effs...>>>{std::move(handler), std::move(computation)});
}

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_EFF_HPP
