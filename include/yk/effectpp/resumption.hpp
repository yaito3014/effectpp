#ifndef YK_EFFECTPP_RESUMPTION_HPP
#define YK_EFFECTPP_RESUMPTION_HPP

#include <concepts>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

namespace yk::effectpp {

namespace detail {

template<class R>
class result_slot {
public:
  template<class U>
  void set(U&& value)
  {
    value_.emplace(std::forward<U>(value));
  }

  [[nodiscard]] R take() { return std::move(*value_); }

private:
  std::optional<R> value_;
};

template<>
class result_slot<void> {
public:
  void take() const noexcept {}
};

using erased_owner = std::unique_ptr<void, void (*)(void*)>;

struct resumption_access;

}  // namespace detail

template<class R, class C>
class resumption {
public:
  resumption(resumption&&) noexcept = default;
  resumption(resumption const&) = delete;
  resumption& operator=(resumption&&) noexcept = default;
  resumption& operator=(resumption const&) = delete;
  ~resumption() = default;

  template<class U = R>
    requires (!std::is_void_v<R>) && std::constructible_from<R, U>
  [[nodiscard]] C resume(U&& value) &&
  {
    slot_->set(std::forward<U>(value));
    return resume_(std::move(computation_));
  }

  [[nodiscard]] C resume() &&
    requires std::is_void_v<R>
  {
    return resume_(std::move(computation_));
  }

private:
  friend detail::resumption_access;

  using resume_pointer = C (*)(detail::erased_owner);

  resumption(detail::erased_owner computation, resume_pointer const resume, detail::result_slot<R>& slot) noexcept
      : computation_(std::move(computation)), resume_(resume), slot_(&slot)
  {
  }

  detail::erased_owner computation_;
  resume_pointer resume_;
  detail::result_slot<R>* slot_;
};

namespace detail {

struct resumption_access {
  template<class R, class C>
  [[nodiscard]] static resumption<R, C> make(erased_owner computation, C (*const resume)(erased_owner), result_slot<R>& slot) noexcept
  {
    return resumption<R, C>{std::move(computation), resume, slot};
  }
};

}  // namespace detail

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_RESUMPTION_HPP
