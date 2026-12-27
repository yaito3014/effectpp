#include <yk/effectpp.hpp>

#include <catch2/catch_test_macros.hpp>

#include "is_all_same.hpp"

#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

using namespace yk::effectpp;

TEST_CASE("eff")
{
  struct Foo {};
  struct Bar {};
  struct Baz {};

  STATIC_REQUIRE(
      is_all_same_v<
          eff<int, Foo, Bar, Baz>,  //
          eff<int, Foo, Baz, Bar>,  //
          eff<int, Bar, Foo, Baz>,  //
          eff<int, Bar, Baz, Foo>,  //
          eff<int, Baz, Foo, Bar>,  //
          eff<int, Baz, Bar, Foo>   //
          >
  );
}

namespace {

struct destruction_counter {
  explicit destruction_counter(int& count) noexcept : count_(&count) {}
  destruction_counter(destruction_counter&& other) noexcept : count_(std::exchange(other.count_, nullptr)) {}
  destruction_counter(destruction_counter const&) = delete;
  destruction_counter& operator=(destruction_counter&&) = delete;
  destruction_counter& operator=(destruction_counter const&) = delete;
  ~destruction_counter()
  {
    if (count_ != nullptr) ++*count_;
  }

private:
  int* count_;
};

eff<int> answer() { co_return 42; }

eff<void> set_flag(bool& flag)
{
  flag = true;
  co_return;
}

eff<std::unique_ptr<int>> make_unique_int(int value) { co_return std::make_unique<int>(value); }

eff<int> add(int lhs, int rhs) { co_return lhs + rhs; }

eff<int> add_three(int a, int b, int c)
{
  int const ab = co_await add(a, b);
  co_return co_await add(ab, c);
}

eff<int> throwing()
{
  throw std::runtime_error("boom");
  co_return 0;
}

eff<int> rethrowing() { co_return co_await throwing(); }

eff<int> recovering()
{
  try {
    co_return co_await throwing();
  } catch (std::runtime_error const&) {
    co_return -1;
  }
}

eff<void> hold(destruction_counter) { co_return; }

eff<void> await_hold(destruction_counter counter, int& seen_after_await, int const& count)
{
  co_await hold(std::move(counter));
  seen_after_await = count;
}

template<class Outer, class Inner>
concept can_await = requires(typename Outer::promise_type promise, Inner inner) { promise.await_transform(static_cast<Inner>(inner)); };

}  // namespace

TEST_CASE("run returns the value of the computation")
{
  CHECK(run(answer()) == 42);
  CHECK(*run(make_unique_int(7)) == 7);
  STATIC_REQUIRE(std::is_same_v<decltype(run(answer())), int>);
  STATIC_REQUIRE(std::is_same_v<decltype(run(set_flag(std::declval<bool&>()))), void>);
}

TEST_CASE("a computation is lazy")
{
  bool flag = false;
  auto computation = set_flag(flag);
  CHECK_FALSE(flag);
  run(std::move(computation));
  CHECK(flag);
}

TEST_CASE("co_await runs a sub-computation and yields its value") { CHECK(run(add_three(1, 2, 3)) == 6); }

TEST_CASE("an exception propagates through co_await and run")
{
  CHECK_THROWS_AS(run(throwing()), std::runtime_error);
  CHECK_THROWS_AS(run(rethrowing()), std::runtime_error);
  CHECK(run(recovering()) == -1);
}

TEST_CASE("a computation destroys its frame")
{
  SECTION("when it is never run")
  {
    int count = 0;
    {
      auto computation = hold(destruction_counter{count});
      CHECK(count == 0);
    }
    CHECK(count == 1);
  }

  SECTION("of a sub-computation at the end of the co_await expression")
  {
    int count = 0;
    int seen_after_await = -1;
    run(await_hold(destruction_counter{count}, seen_after_await, count));
    CHECK(seen_after_await == 1);
  }

  SECTION("when another computation is move-assigned over it")
  {
    int first = 0;
    int second = 0;
    auto computation = hold(destruction_counter{first});
    computation = hold(destruction_counter{second});
    CHECK(first == 1);
    CHECK(second == 0);
  }
}

TEST_CASE("eff is move-only")
{
  STATIC_REQUIRE(std::is_nothrow_move_constructible_v<eff<int>>);
  STATIC_REQUIRE(std::is_nothrow_move_assignable_v<eff<int>>);
  STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<eff<int>>);
  STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<eff<int>>);
}

TEST_CASE("co_await accepts an rvalue computation whose row is a subset")
{
  struct Foo {};
  struct Bar {};

  STATIC_REQUIRE(can_await<eff<int, Foo, Bar>, eff<int, Foo>&&>);
  STATIC_REQUIRE(can_await<eff<int, Foo, Bar>, eff<void, Bar, Foo>&&>);
  STATIC_REQUIRE(can_await<eff<int, Foo>, eff<void>&&>);
  STATIC_REQUIRE_FALSE(can_await<eff<int, Foo>, eff<int, Bar>&&>);
  STATIC_REQUIRE_FALSE(can_await<eff<int>, eff<int, Foo>&&>);
  STATIC_REQUIRE_FALSE(can_await<eff<int, Foo>, eff<int, Foo>&>);
}
