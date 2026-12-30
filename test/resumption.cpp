#include <yk/effectpp.hpp>

#include <catch2/catch_test_macros.hpp>

#include <concepts>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace yk::effectpp;

namespace {

struct asker {
  struct ask {
    using result_type = int;
  };
  using operations = operation_list<ask>;
};

struct failure {
  struct fail {
    using result_type = void;
  };
  using operations = operation_list<fail>;
};

struct producer {
  struct yield {
    using result_type = void;
    int value;
  };
  using operations = operation_list<yield>;
};

struct logger {
  struct info {
    using result_type = void;
    std::string message;
  };
  using operations = operation_list<info>;
};

struct mixed {
  struct direct {
    using result_type = int;
  };
  struct resumed {
    using result_type = int;
  };
  using operations = operation_list<direct, resumed>;
};

struct vector_logger {
  std::vector<std::string>* lines;
  void operator()(logger::info info) const { lines->push_back(std::move(info.message)); }
};

struct answer_then_double {
  int answer;

  template<class C>
  C operator()(asker::ask, resumption<int, C> k) const
  {
    int const result = co_await std::move(k).resume(answer);
    co_return result * 2;
  }
};

struct answer_in_tail {
  int answer;

  template<class C>
  C operator()(asker::ask, resumption<int, C> k) const
  {
    return std::move(k).resume(answer);
  }
};

struct to_optional {
  template<class T>
  std::optional<T> on_return(T value) const
  {
    return value;
  }

  template<class C>
  C operator()(failure::fail, resumption<void, C>) const
  {
    co_return std::nullopt;
  }
};

struct completed {
  bool on_return() const { return true; }

  template<class C>
  C operator()(failure::fail, resumption<void, C>) const
  {
    co_return false;
  }
};

struct throwing_clause {
  template<class C>
  C operator()(asker::ask, resumption<int, C>) const
  {
    throw std::runtime_error{"clause"};
  }
};

struct recover_with {
  int fallback;

  template<class C>
  C operator()(asker::ask, resumption<int, C> k) const
  {
    try {
      co_return co_await std::move(k).resume(0);
    } catch (std::runtime_error const&) {
      co_return fallback;
    }
  }
};

struct logging_answer {
  template<class C>
  C operator()(asker::ask, resumption<int, C> k) const
  {
    co_yield logger::info{"asked"};
    int const result = co_await std::move(k).resume(1);
    co_yield logger::info{"answered " + std::to_string(result)};
    co_return result;
  }
};

struct mixed_handler {
  int operator()(mixed::direct) const { return 1; }

  template<class C>
  C operator()(mixed::resumed, resumption<int, C> k) const
  {
    return std::move(k).resume(10);
  }
};

struct describing {
  std::string on_return(int value) const { return std::to_string(value); }
  int operator()(asker::ask) const { return 4; }
};

struct step {
  std::optional<int> value;
  std::optional<resumption<void, eff<step>>> rest;
};

struct stepping {
  step on_return() const { return {}; }

  eff<step> operator()(producer::yield yielded, resumption<void, eff<step>> k) const { co_return step{yielded.value, std::move(k)}; }
};

struct destruction_flag {
  bool* destroyed;
  explicit destruction_flag(bool& flag) noexcept : destroyed(&flag) {}
  destruction_flag(destruction_flag&& other) noexcept : destroyed(std::exchange(other.destroyed, nullptr)) {}
  destruction_flag(destruction_flag const&) = delete;
  destruction_flag& operator=(destruction_flag&&) = delete;
  destruction_flag& operator=(destruction_flag const&) = delete;
  ~destruction_flag()
  {
    if (destroyed != nullptr) *destroyed = true;
  }
};

struct failing_handler : destruction_flag {
  using destruction_flag::destruction_flag;

  template<class C>
  C operator()(failure::fail, resumption<void, C>) const
  {
    co_return -1;
  }
};

struct dropping_early {
  bool const* body_destroyed;

  template<class C>
  C operator()(failure::fail, resumption<void, C> k) const
  {
    {
      auto const dropped = std::move(k);
    }
    co_return *body_destroyed ? 1 : 0;
  }
};

struct abandoning_resumed {
  bool const* body_destroyed;

  template<class C>
  C operator()(failure::fail, resumption<void, C> k) const
  {
    {
      auto const abandoned = std::move(k).resume();
    }
    co_return *body_destroyed ? 1 : 0;
  }
};

eff<int, asker> ask_once() { co_return (co_yield asker::ask{}) + 1; }

eff<int, asker> ask_twice()
{
  int const first = co_yield asker::ask{};
  int const second = co_yield asker::ask{};
  co_return first + second;
}

eff<int, asker> ask_in_sub() { co_return (co_await ask_once()) + 100; }

eff<int, asker> ask_then_throw()
{
  co_yield asker::ask{};
  throw std::runtime_error{"body"};
}

eff<int, asker, logger> ask_and_log()
{
  int const value = co_yield asker::ask{};
  co_yield logger::info{"body " + std::to_string(value)};
  co_return value;
}

eff<int, failure> fail_if(bool const condition)
{
  if (condition) co_yield failure::fail{};
  co_return 5;
}

eff<void, failure> fail_void_if(bool const condition)
{
  if (condition) co_yield failure::fail{};
}

eff<int, failure> fail_holding(bool& destroyed, bool& reached_end)
{
  destruction_flag const local{destroyed};
  co_yield failure::fail{};
  reached_end = true;
  co_return 0;
}

eff<int, mixed> use_mixed()
{
  int const direct = co_yield mixed::direct{};
  int const resumed = co_yield mixed::resumed{};
  co_return direct + resumed;
}

eff<void, producer> produce(bool& destroyed)
{
  destruction_flag const local{destroyed};
  co_yield producer::yield{1};
  co_yield producer::yield{2};
}

template<class K, class... Args>
concept resumable_as_rvalue = requires(K k, Args... args) { std::move(k).resume(std::forward<Args>(args)...); };

template<class K, class... Args>
concept resumable_as_lvalue = requires(K k, Args... args) { k.resume(std::forward<Args>(args)...); };

template<class E, class Eff, class H>
concept can_handle = requires(Eff computation, H handler) { handle<E>(std::move(computation), std::move(handler)); };

}  // namespace

TEST_CASE("a clause continues the computation through its resumption and sees the result")
{
  CHECK(run(handle<asker>(ask_once(), answer_then_double{.answer = 20})) == 42);
  CHECK(run(handle<asker>(ask_twice(), answer_then_double{.answer = 3})) == 24);
  CHECK(run(handle<asker>(ask_in_sub(), answer_then_double{.answer = 20})) == 242);
}

TEST_CASE("a clause may return the resumed computation itself") { CHECK(run(handle<asker>(ask_twice(), answer_in_tail{.answer = 4})) == 8); }

TEST_CASE("dropping the resumption aborts the computation")
{
  CHECK(run(handle<failure>(fail_if(false), to_optional{})) == std::optional{5});
  CHECK(run(handle<failure>(fail_if(true), to_optional{})) == std::nullopt);

  bool destroyed = false;
  bool reached_end = false;
  CHECK(run(handle<failure>(fail_holding(destroyed, reached_end), failing_handler{destroyed})) == -1);
  CHECK(destroyed);
  CHECK_FALSE(reached_end);
}

TEST_CASE("the handler outlives a resumption dropped inside its clause")
{
  bool destroyed = false;
  bool reached_end = false;
  CHECK(run(handle<failure>(fail_holding(destroyed, reached_end), dropping_early{&destroyed})) == 1);
}

TEST_CASE("destroying a resumed computation that never ran aborts the computation")
{
  bool destroyed = false;
  bool reached_end = false;
  CHECK(run(handle<failure>(fail_holding(destroyed, reached_end), abandoning_resumed{&destroyed})) == 1);
  CHECK_FALSE(reached_end);
}

TEST_CASE("an aborted computation destroys its handler")
{
  bool body_destroyed = false;
  bool reached_end = false;
  bool handler_destroyed = false;
  {
    auto computation = handle<failure>(fail_holding(body_destroyed, reached_end), failing_handler{handler_destroyed});
    CHECK_FALSE(handler_destroyed);
    CHECK(run(std::move(computation)) == -1);
  }
  CHECK(handler_destroyed);
}

TEST_CASE("on_return maps the result of the handled computation")
{
  STATIC_REQUIRE(std::same_as<decltype(handle<failure>(fail_if(false), to_optional{})), eff<std::optional<int>>>);
  STATIC_REQUIRE(std::same_as<decltype(handle<failure>(fail_void_if(false), completed{})), eff<bool>>);
  STATIC_REQUIRE(std::same_as<decltype(handle<asker>(ask_once(), describing{})), eff<std::string>>);
  STATIC_REQUIRE(std::same_as<decltype(handle<asker>(ask_and_log(), describing{})), eff<std::string, logger>>);

  CHECK(run(handle<failure>(fail_void_if(false), completed{})));
  CHECK_FALSE(run(handle<failure>(fail_void_if(true), completed{})));
  CHECK(run(handle<asker>(ask_once(), describing{})) == "5");
}

TEST_CASE("an exception thrown by a clause leaves through handle") { CHECK_THROWS_AS(run(handle<asker>(ask_once(), throwing_clause{})), std::runtime_error); }

TEST_CASE("an exception thrown after resuming reaches the clause") { CHECK(run(handle<asker>(ask_then_throw(), recover_with{.fallback = 9})) == 9); }

TEST_CASE("a clause performs the remaining effects of the computation")
{
  std::vector<std::string> lines;
  CHECK(run(handle<logger>(handle<asker>(ask_and_log(), logging_answer{}), vector_logger{&lines})) == 1);
  CHECK(lines == std::vector<std::string>{"asked", "body 1", "answered 1"});
}

TEST_CASE("one handler mixes direct and resumption clauses") { CHECK(run(handle<mixed>(use_mixed(), mixed_handler{})) == 11); }

TEST_CASE("a stored resumption continues the computation later")
{
  bool destroyed = false;
  step first = run(handle<producer>(produce(destroyed), stepping{}));
  REQUIRE(first.value == 1);
  REQUIRE(first.rest.has_value());

  step second = run(std::move(*first.rest).resume());
  REQUIRE(second.value == 2);
  REQUIRE(second.rest.has_value());
  CHECK_FALSE(destroyed);

  step const last = run(std::move(*second.rest).resume());
  CHECK_FALSE(last.value.has_value());
  CHECK_FALSE(last.rest.has_value());
  CHECK(destroyed);
}

TEST_CASE("destroying a stored resumption destroys the computation")
{
  bool destroyed = false;
  {
    step const first = run(handle<producer>(produce(destroyed), stepping{}));
    REQUIRE(first.rest.has_value());
    CHECK_FALSE(destroyed);
  }
  CHECK(destroyed);
}

TEST_CASE("resumption is move-only")
{
  using k = resumption<int, eff<int>>;
  STATIC_REQUIRE(std::is_nothrow_move_constructible_v<k>);
  STATIC_REQUIRE(std::is_nothrow_move_assignable_v<k>);
  STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<k>);
  STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<k>);
}

TEST_CASE("a resumption is resumed once, as an rvalue, with the result of its operation")
{
  using with_int = resumption<int, eff<int>>;
  using with_void = resumption<void, eff<int>>;

  STATIC_REQUIRE(resumable_as_rvalue<with_int, int>);
  STATIC_REQUIRE_FALSE(resumable_as_lvalue<with_int, int>);
  STATIC_REQUIRE_FALSE(resumable_as_rvalue<with_int>);
  STATIC_REQUIRE_FALSE(resumable_as_rvalue<with_int, char const*>);
  STATIC_REQUIRE(resumable_as_rvalue<with_void>);
  STATIC_REQUIRE_FALSE(resumable_as_rvalue<with_void, int>);
}

TEST_CASE("a handler is checked against the computation it handles")
{
  STATIC_REQUIRE(handler_for<answer_then_double, asker, eff<int, asker>>);
  STATIC_REQUIRE(handler_for<to_optional, failure, eff<int, failure>>);
  STATIC_REQUIRE(handler_for<stepping, producer, eff<void, producer>>);
  STATIC_REQUIRE_FALSE(handler_for<stepping, producer, eff<int, producer>>);
  STATIC_REQUIRE_FALSE(handler_for<answer_then_double, failure, eff<int, failure>>);

  STATIC_REQUIRE(can_handle<producer, eff<void, producer>, stepping>);
  STATIC_REQUIRE_FALSE(can_handle<producer, eff<int, producer>, stepping>);
}
