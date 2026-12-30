#include <yk/effectpp.hpp>

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace yk::effectpp;

namespace {

struct logger {
  struct info {
    using result_type = void;
    std::string message;
  };
  using operations = operation_list<info>;
};

struct counter {
  struct next {
    using result_type = int;
  };
  struct peek {
    using result_type = int;
  };
  using operations = operation_list<next, peek>;
};

struct vector_logger {
  std::vector<std::string>* lines;
  void operator()(logger::info info) const { lines->push_back(std::move(info.message)); }
};

struct counting {
  int value = 0;
  int operator()(counter::next) { return value++; }
  int operator()(counter::peek) const { return value; }
};

struct only_next {
  int operator()(counter::next) { return 0; }
};

struct wrong_result {
  std::string operator()(counter::next) { return {}; }
  int operator()(counter::peek) const { return 0; }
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
  void operator()(logger::info) const {}
};

struct destruction_recorder {
  std::vector<std::string>* order;
  std::string name;
  destruction_recorder(std::vector<std::string>& order, std::string name) : order(&order), name(std::move(name)) {}
  destruction_recorder(destruction_recorder&& other) noexcept : order(std::exchange(other.order, nullptr)), name(std::move(other.name)) {}
  destruction_recorder(destruction_recorder const&) = delete;
  destruction_recorder& operator=(destruction_recorder&&) = delete;
  destruction_recorder& operator=(destruction_recorder const&) = delete;
  ~destruction_recorder()
  {
    if (order != nullptr) order->push_back(name);
  }
};

struct recording_logger : destruction_recorder {
  using destruction_recorder::destruction_recorder;
  void operator()(logger::info) const {}
};

eff<void, logger> hold(destruction_recorder) { co_return; }

eff<int, counter> take_two()
{
  int const first = co_yield counter::next{};
  int const second = co_yield counter::next{};
  co_return first * 10 + second;
}

eff<int, counter> take_four()
{
  int const high = co_await take_two();
  int const low = co_await take_two();
  co_return high * 100 + low;
}

eff<void, logger> greet(std::string name) { co_yield logger::info{"hello " + std::move(name)}; }

eff<int, counter, logger> count_and_log()
{
  int const value = co_yield counter::next{};
  co_yield logger::info{std::to_string(value)};
  co_await greet("sub");
  co_return co_yield counter::peek{};
}

eff<int, counter> shadowed()
{
  int const outer_before = co_yield counter::next{};
  int const inner = co_await handle<counter>(take_two(), counting{.value = 7});
  int const outer_after = co_yield counter::next{};
  co_return outer_before * 10000 + inner * 10 + outer_after;
}

eff<void, logger> log_then_throw()
{
  co_yield logger::info{"before"};
  throw std::runtime_error("boom");
}

template<class Eff, class Op>
concept can_perform = requires(typename Eff::promise_type promise, Op operation) { promise.yield_value(std::move(operation)); };

template<class E, class Eff, class H>
concept can_handle = requires(Eff computation, H handler) { handle<E>(std::move(computation), std::move(handler)); };

}  // namespace

TEST_CASE("handle answers the operations of its effect")
{
  CHECK(run(handle<counter>(take_two(), counting{})) == 1);
  CHECK(run(handle<counter>(take_two(), counting{.value = 3})) == 34);
}

TEST_CASE("an operation performed in a sub-computation reaches the handler") { CHECK(run(handle<counter>(take_four(), counting{})) == 123); }

TEST_CASE("handle removes its effect from the row")
{
  STATIC_REQUIRE(std::is_same_v<decltype(handle<counter>(take_two(), counting{})), eff<int>>);
  STATIC_REQUIRE(std::is_same_v<decltype(handle<counter>(count_and_log(), counting{})), eff<int, logger>>);
  STATIC_REQUIRE(std::is_same_v<decltype(handle<logger>(count_and_log(), vector_logger{})), eff<int, counter>>);
  STATIC_REQUIRE(std::is_same_v<decltype(handle<logger>(greet(""), vector_logger{})), eff<void>>);
}

TEST_CASE("effects are handled one at a time in either order")
{
  SECTION("counter inside logger")
  {
    std::vector<std::string> lines;
    CHECK(run(handle<logger>(handle<counter>(count_and_log(), counting{.value = 5}), vector_logger{&lines})) == 6);
    CHECK(lines == std::vector<std::string>{"5", "hello sub"});
  }

  SECTION("logger inside counter")
  {
    std::vector<std::string> lines;
    CHECK(run(handle<counter>(handle<logger>(count_and_log(), vector_logger{&lines}), counting{.value = 5})) == 6);
    CHECK(lines == std::vector<std::string>{"5", "hello sub"});
  }
}

TEST_CASE("the innermost handler of an effect answers") { CHECK(run(handle<counter>(shadowed(), counting{})) == 781); }

TEST_CASE("a handler passed by reference keeps its state")
{
  counting handler{.value = 2};
  CHECK(run(handle<counter>(take_two(), std::ref(handler))) == 23);
  CHECK(handler.value == 4);
}

TEST_CASE("the handler lives until the handled computation is destroyed")
{
  bool destroyed = false;
  {
    auto computation = handle<logger>(greet("x"), destruction_flag{destroyed});
    CHECK_FALSE(destroyed);
    run(std::move(computation));
  }
  CHECK(destroyed);
}

TEST_CASE("a handled computation that never runs is destroyed before its handler")
{
  std::vector<std::string> order;
  {
    auto const computation = handle<logger>(hold(destruction_recorder{order, "body"}), recording_logger{order, "handler"});
  }
  CHECK(order == std::vector<std::string>{"body", "handler"});
}

TEST_CASE("an exception propagates through handle")
{
  std::vector<std::string> lines;
  CHECK_THROWS_AS(run(handle<logger>(log_then_throw(), vector_logger{&lines})), std::runtime_error);
  CHECK(lines == std::vector<std::string>{"before"});
}

TEST_CASE("co_yield accepts only operations of the effects in the row")
{
  STATIC_REQUIRE(can_perform<eff<int, counter>, counter::next>);
  STATIC_REQUIRE(can_perform<eff<int, counter, logger>, logger::info>);
  STATIC_REQUIRE_FALSE(can_perform<eff<int, counter>, logger::info>);
  STATIC_REQUIRE_FALSE(can_perform<eff<int>, counter::next>);
  STATIC_REQUIRE_FALSE(can_perform<eff<int, counter>, int>);
}

TEST_CASE("handle requires the effect in the row and a handler for every operation")
{
  STATIC_REQUIRE(handler_for<counting, counter, eff<int, counter>>);
  STATIC_REQUIRE(handler_for<std::reference_wrapper<counting>, counter, eff<int, counter>>);
  STATIC_REQUIRE_FALSE(handler_for<only_next, counter, eff<int, counter>>);
  STATIC_REQUIRE_FALSE(handler_for<wrong_result, counter, eff<int, counter>>);
  STATIC_REQUIRE_FALSE(handler_for<counting, logger, eff<int, logger>>);
  STATIC_REQUIRE_FALSE(handler_for<counting, int, eff<int>>);

  STATIC_REQUIRE(can_handle<counter, eff<int, counter>, counting>);
  STATIC_REQUIRE_FALSE(can_handle<counter, eff<int, counter>, only_next>);
  STATIC_REQUIRE_FALSE(can_handle<counter, eff<int, logger>, counting>);
  STATIC_REQUIRE_FALSE(can_handle<counter, eff<int>, counting>);
}
