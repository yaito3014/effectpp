#ifndef YK_EFFECTPP_EFF_HPP
#define YK_EFFECTPP_EFF_HPP

#include <yk/effectpp/detail/type_list.hpp>

#include <concepts>
#include <coroutine>
#include <exception>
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
      return typename eff_impl<U, type_list<Subs...>>::awaiter{std::move(sub)};
    }

  private:
    friend eff_impl;

    std::coroutine_handle<> continuation_ = std::noop_coroutine();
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

  std::coroutine_handle<promise_type> handle_;
};

}  // namespace detail

template<class T>
T run(detail::eff_impl<T, detail::type_list<>> computation)
{
  computation.handle_.resume();
  return computation.handle_.promise().take();
}

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_EFF_HPP
