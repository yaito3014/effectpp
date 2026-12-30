#ifndef YK_EFFECTPP_EFF_HPP
#define YK_EFFECTPP_EFF_HPP

#include <yk/effectpp/detail/type_list.hpp>
#include <yk/effectpp/effect.hpp>

#include <concepts>
#include <coroutine>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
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

  [[nodiscard]] bool await_ready() const noexcept { return !handler_->template suspends<Op>(); }

  [[nodiscard]] std::coroutine_handle<> await_suspend(std::coroutine_handle<> const performer)
  {
    return handler_->template suspend<Op>(operation_, suspension_, performer);
  }

  typename Op::result_type await_resume()
  {
    if (suspension_.take != nullptr) return suspension_.take(suspension_.clause);
    if (handler_->template suspends<Op>()) return suspension_.slot.take();
    return handler_->template perform<Op>(std::move(operation_));
  }

private:
  evidence<E> const* handler_;
  Op operation_;
  suspension<typename Op::result_type> suspension_;
};

struct transfer_awaiter {
  std::coroutine_handle<> target;

  [[nodiscard]] bool await_ready() const noexcept { return false; }
  [[nodiscard]] std::coroutine_handle<> await_suspend(std::coroutine_handle<>) const noexcept { return target; }
  void await_resume() const noexcept {}
};

template<class H, class T>
struct answer {
  using type = T;
  static constexpr bool mapped = false;
};

template<class H, class T>
  requires requires(H& handler) { handler.on_return(std::declval<T>()); }
struct answer<H, T> {
  using type = decltype(std::declval<H&>().on_return(std::declval<T>()));
  static constexpr bool mapped = true;
};

template<class H>
  requires requires(H& handler) { handler.on_return(); }
struct answer<H, void> {
  using type = decltype(std::declval<H&>().on_return());
  static constexpr bool mapped = true;
};

template<class Awaited, class R>
struct awaited_row {};

template<class U, class... Reqs, class R>
  requires (std::is_void_v<R> ? std::is_void_v<U> : std::convertible_to<U, R>)
struct awaited_row<eff_impl<U, type_list<Reqs...>>, R> {
  using type = type_list<Reqs...>;
};

template<class H, class Op>
concept awaitable_clause = std::invocable<H&, Op> && requires { typename awaited_row<std::invoke_result_t<H&, Op>, typename Op::result_type>::type; };

template<class H, class Ops, class C>
inline constexpr bool handles_all_v = false;

template<class H, class... Ops, class C>
inline constexpr bool handles_all_v<H, operation_list<Ops...>, C> =
    ((resumption_clause<H, Ops, C> || awaitable_clause<H, Ops> || direct_clause<H, Ops>) && ...);

template<class Declared>
struct declared_effects {};

template<class... Effs>
struct declared_effects<effect_list<Effs...>> {
  using type = type_list<Effs...>;
};

template<class H, class Ops>
struct requirements {};

template<class H>
struct requirements<H, operation_list<>> {
  using type = type_list<>;
};

template<class H>
  requires requires { typename H::requirements; }
struct requirements<H, operation_list<>> : declared_effects<typename H::requirements> {};

template<class H, class Op, class... Ops>
struct requirements<H, operation_list<Op, Ops...>> : requirements<H, operation_list<Ops...>> {};

template<class H, class Op, class... Ops>
  requires awaitable_clause<H, Op>
struct requirements<H, operation_list<Op, Ops...>> {
  using type = type_list_concat_t<
      typename awaited_row<std::invoke_result_t<H&, Op>, typename Op::result_type>::type, typename requirements<H, operation_list<Ops...>>::type>;
};

template<class E, class H, class Body>
struct handled_result {};

template<class E, class H, class T, class... Effs>
  requires requires { typename requirements<H, typename E::operations>::type; }
struct handled_result<E, H, eff_impl<T, type_list<Effs...>>> {
  using row = type_list_sort_t<
      type_list_unique_t<type_list_concat_t<type_list_remove_t<type_list<Effs...>, E>, typename requirements<H, typename E::operations>::type>>,
      type_order_less>;
  using type = eff_impl<typename answer<H, T>::type, row>;
};

template<class Row>
struct evidence_tuple;

template<class... Effs>
struct evidence_tuple<type_list<Effs...>> {
  using type = std::tuple<evidence<Effs> const*...>;
};

template<class E, class H, class T, class... Effs>
class handler_node;

template<class Node>
struct step {
  Node* node;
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

    template<class Node>
      requires std::same_as<typename Node::result_type, eff_impl>
    [[nodiscard]] transfer_awaiter await_transform(step<Node> const request) noexcept
    {
      return {request.node->attach(std::coroutine_handle<promise_type>::from_promise(*this), evidence_)};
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

    template<class E, class H, class U, class... Subs>
    friend class handler_node;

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

  template<class E, class H, class U, class... Subs>
  friend class handler_node;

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

// Must reach a coroutine as one parameter: separate parameter copies are destroyed in an unspecified order, and the
// computation has to be destroyed before its handler.
template<class H, class Body>
struct installation {
  H handler;
  Body computation;
};

template<class E, class H, class T, class... Effs>
class handler_node {
public:
  using body_type = eff_impl<T, type_list<Effs...>>;
  using result_type = typename handled_result<E, H, body_type>::type;
  using outer_evidence = typename evidence_tuple<typename handled_result<E, H, body_type>::row>::type;

  static constexpr bool has_resumption_clause = has_resumption_clause_v<H, typename E::operations, result_type>;

  handler_node(H&& handler, body_type&& body) noexcept(std::is_nothrow_move_constructible_v<H>)
      : handler_(std::move(handler)), body_(std::move(body)), clauses_(make_evidence(this, std::type_identity<typename E::operations>{}))
  {
  }
  handler_node(handler_node const&) = delete;
  handler_node& operator=(handler_node const&) = delete;
  ~handler_node() = default;

  [[nodiscard]] static result_type start(body_type body, H handler)
  {
    return drive(own(*std::make_unique<handler_node>(std::move(handler), std::move(body)).release()));
  }

  [[nodiscard]] static result_type drive_in_frame(installation<H, body_type> installed)
  {
    handler_node node{std::move(installed.handler), std::move(installed.computation)};
    co_await step<handler_node>{&node};
    co_return node.finish();
  }

  // The evidence is taken on the first call only: frames that already ran keep the pointers they were given.
  [[nodiscard]] std::coroutine_handle<> attach(std::coroutine_handle<> const driver, outer_evidence const& outer) noexcept
  {
    driver_ = driver;
    body_.handle_.promise().continuation_ = driver;
    if (!resume_point_) {
      outer_ = outer;
      (body_.bind(this->template evidence_for<Effs>()), ...);
      resume_point_ = body_.handle_;
    }
    return resume_point_;
  }

private:
  struct release {
    void operator()(handler_node* const node) const noexcept
    {
      if (--node->owners_ == 0) delete node;
    }
  };

  // Shares the handler, which a clause may use until the frame that called it ends.
  using reference = std::unique_ptr<handler_node, release>;

  [[nodiscard]] static reference share(handler_node& node) noexcept
  {
    ++node.owners_;
    return reference{&node};
  }

  struct abort_and_release {
    void operator()(handler_node* const owned) const noexcept
    {
      reference const node{owned};
      body_type const aborted{std::move(node->body_)};
    }
  };

  // The one owner of the body: a resumption, or the computation that resuming it returned.
  using body_owner = std::unique_ptr<handler_node, abort_and_release>;

  [[nodiscard]] static body_owner own(handler_node& node) noexcept
  {
    ++node.owners_;
    return body_owner{&node};
  }

  [[nodiscard]] static result_type drive(body_owner body)
  {
    reference const node = share(*body);
    co_await step<handler_node>{node.get()};
    if (auto const clause = std::exchange(node->pending_, nullptr)) co_return co_await clause(std::move(body));
    co_return node->finish();
  }

  template<class... Ops>
  [[nodiscard]] static evidence<E> make_evidence(handler_node* const self, std::type_identity<operation_list<Ops...>>) noexcept
  {
    return evidence<E>{self, make_clause<Ops>()...};
  }

  template<class Op>
  [[nodiscard]] static clause<Op> make_clause() noexcept
  {
    using operation_result = typename Op::result_type;
    if constexpr (resumption_clause<H, Op, result_type>) {
      return {
          .direct = nullptr,
          .suspend = [](void* const context, Op& operation, suspension<operation_result>& state, std::coroutine_handle<> const performer) {
            auto& node = *static_cast<handler_node*>(context);
            node.operation_ = std::addressof(operation);
            node.slot_ = &state.slot;
            node.resume_point_ = performer;
            node.pending_ = [](body_owner owner) -> result_type {
              handler_node& node = *owner;
              return std::invoke_r<result_type>(
                  node.handler_, std::move(*static_cast<Op*>(node.operation_)),
                  resumption_access::make<operation_result, result_type>(
                      erase(std::move(owner)), &resume, *static_cast<result_slot<operation_result>*>(node.slot_)
                  )
              );
            };
            return node.driver_;
          },
      };
    } else if constexpr (awaitable_clause<H, Op>) {
      return {
          .direct = nullptr,
          .suspend = [](void* const context, Op& operation, suspension<operation_result>& state, std::coroutine_handle<> const performer) {
            auto& node = *static_cast<handler_node*>(context);
            return node.await_clause(std::invoke(node.handler_, std::move(operation)), state, performer);
          },
      };
    } else {
      return {
          .direct = [](void* const context, Op&& operation) -> operation_result {
            return std::invoke_r<operation_result>(static_cast<handler_node*>(context)->handler_, std::move(operation));
          },
          .suspend = nullptr,
      };
    }
  }

  template<class Sub>
  [[nodiscard]] evidence<Sub> const* evidence_for() const noexcept
  {
    if constexpr (std::same_as<Sub, E>) {
      return &clauses_;
    } else {
      return std::get<evidence<Sub> const*>(outer_);
    }
  }

  template<class U, class... Reqs, class R>
  [[nodiscard]] std::coroutine_handle<> await_clause(
      eff_impl<U, type_list<Reqs...>> computation, suspension<R>& state, std::coroutine_handle<> const performer
  ) const noexcept
  {
    (computation.bind(std::get<evidence<Reqs> const*>(outer_)), ...);
    computation.handle_.promise().continuation_ = performer;
    state.take = [](std::coroutine_handle<> const frame) -> R {
      return std::coroutine_handle<typename eff_impl<U, type_list<Reqs...>>::promise_type>::from_address(frame.address()).promise().take();
    };
    state.clause = std::exchange(computation.handle_, nullptr);
    return state.clause;
  }

  [[nodiscard]] static erased_owner erase(body_owner owner) noexcept
  {
    return erased_owner{owner.release(), [](void* const erased) { abort_and_release{}(static_cast<handler_node*>(erased)); }};
  }

  [[nodiscard]] static result_type resume(erased_owner owner) { return drive(body_owner{static_cast<handler_node*>(owner.release())}); }

  typename answer<H, T>::type finish()
  {
    if constexpr (!answer<H, T>::mapped) {
      return body_.handle_.promise().take();
    } else if constexpr (std::is_void_v<T>) {
      body_.handle_.promise().take();
      return handler_.on_return();
    } else {
      return handler_.on_return(body_.handle_.promise().take());
    }
  }

  H handler_;
  body_type body_;
  evidence<E> clauses_;
  outer_evidence outer_{};
  std::coroutine_handle<> driver_;
  std::coroutine_handle<> resume_point_;
  result_type (*pending_)(body_owner) = nullptr;
  void* operation_ = nullptr;
  void* slot_ = nullptr;
  std::size_t owners_ = 0;
};

}  // namespace detail

template<class H, class E, class Body>
concept handler_for = std::move_constructible<H> && requires {
  typename E::operations;
  typename detail::handled_result<E, H, Body>::type;
} && detail::handles_all_v<H, typename E::operations, typename detail::handled_result<E, H, Body>::type>;

template<class T>
T run(detail::eff_impl<T, detail::type_list<>> computation)
{
  computation.handle_.resume();
  return computation.handle_.promise().take();
}

template<class E, class T, class... Effs, handler_for<E, detail::eff_impl<T, detail::type_list<Effs...>>> H>
  requires detail::is_in_v<E, Effs...>
typename detail::handled_result<E, H, detail::eff_impl<T, detail::type_list<Effs...>>>::type handle(
    detail::eff_impl<T, detail::type_list<Effs...>> computation, H handler
)
{
  using node = detail::handler_node<E, H, T, Effs...>;
  if constexpr (node::has_resumption_clause) {
    return node::start(std::move(computation), std::move(handler));
  } else {
    return node::drive_in_frame({std::move(handler), std::move(computation)});
  }
}

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_EFF_HPP
