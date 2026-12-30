#include <yk/effectpp.hpp>

#include <catch2/catch_test_macros.hpp>

#include <expected>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>

using namespace yk::effectpp;

namespace {

eff<int, error<std::string>> divide(int const a, int const b)
{
  if (b == 0) co_yield error<std::string>::raise{"division by zero"};
  co_return a / b;
}

eff<int, error<std::string>> divide_twice(int const a, int const b, int const c)
{
  int const first = co_await divide(a, b);
  co_return co_await divide(first, c);
}

struct set_on_destruction {
  bool* destroyed;
  ~set_on_destruction() { *destroyed = true; }
};

eff<void, error<int>> raise_if(bool const raises, bool& destroyed, bool& continued)
{
  set_on_destruction const guard{&destroyed};
  if (raises) co_yield error<int>::raise{7};
  continued = true;
}

eff<int, error<int>, error<std::string>> raise_either(bool const number)
{
  if (number) co_yield error<int>::raise{3};
  co_yield error<std::string>::raise{"text"};
  co_return 0;
}

eff<std::unique_ptr<int>, error<std::unique_ptr<int>>> move_only(bool const raises)
{
  if (raises) co_yield error<std::unique_ptr<int>>::raise{std::make_unique<int>(1)};
  co_return std::make_unique<int>(2);
}

eff<int, error<int>> same_types(bool const raises)
{
  if (raises) co_yield error<int>::raise{1};
  co_return 2;
}

eff<std::expected<int, int>, error<int>> returns_expected() { co_return std::unexpected{5}; }

eff<int, error<int>> throws()
{
  throw std::runtime_error{"unexpected"};
  co_return 0;
}

eff<int, error<int>, state<int>> put_then_raise()
{
  co_yield state<int>::put{10};
  co_yield error<int>::raise{1};
  co_return 0;
}

}  // namespace

TEST_CASE("error::run returns the value of a computation that raises nothing")
{
  std::expected<int, std::string> const result = run(error<std::string>::run(divide(6, 3)));
  CHECK(result == 2);
  STATIC_REQUIRE(std::is_same_v<decltype(error<std::string>::run(divide(6, 3))), eff<std::expected<int, std::string>>>);
}

TEST_CASE("error::run returns the raised error") { CHECK(run(error<std::string>::run(divide(6, 0))) == std::unexpected{"division by zero"}); }

TEST_CASE("an error raised in a sub-computation ends its callers")
{
  CHECK(run(error<std::string>::run(divide_twice(12, 3, 2))) == 2);
  CHECK(run(error<std::string>::run(divide_twice(12, 0, 2))) == std::unexpected{"division by zero"});
}

TEST_CASE("raising destroys the computation without continuing it")
{
  bool destroyed = false;
  bool continued = false;
  std::expected<void, int> const result = run(error<int>::run(raise_if(true, destroyed, continued)));
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error() == 7);
  CHECK(destroyed);
  CHECK_FALSE(continued);
}

TEST_CASE("error::run of a void computation that raises nothing has a value")
{
  bool destroyed = false;
  bool continued = false;
  CHECK(run(error<int>::run(raise_if(false, destroyed, continued))).has_value());
  CHECK(continued);
}

TEST_CASE("errors of different types are distinct effects")
{
  STATIC_REQUIRE(std::is_same_v<decltype(error<int>::run(raise_either(true))), eff<std::expected<int, int>, error<std::string>>>);

  auto const number = run(error<std::string>::run(error<int>::run(raise_either(true))));
  REQUIRE(number.has_value());
  CHECK(*number == std::unexpected{3});

  auto const text = run(error<std::string>::run(error<int>::run(raise_either(false))));
  REQUIRE_FALSE(text.has_value());
  CHECK(text.error() == "text");
}

TEST_CASE("values and errors may be move-only")
{
  auto const value = run(error<std::unique_ptr<int>>::run(move_only(false)));
  REQUIRE(value.has_value());
  CHECK(**value == 2);

  auto const raised = run(error<std::unique_ptr<int>>::run(move_only(true)));
  REQUIRE_FALSE(raised.has_value());
  CHECK(*raised.error() == 1);
}

TEST_CASE("a value and an error of the same type stay apart")
{
  CHECK(run(error<int>::run(same_types(false))) == 2);
  CHECK(run(error<int>::run(same_types(true))) == std::unexpected{1});
}

TEST_CASE("an expected returned by the computation is a value")
{
  std::expected<std::expected<int, int>, int> const result = run(error<int>::run(returns_expected()));
  REQUIRE(result.has_value());
  CHECK(*result == std::unexpected{5});
}

TEST_CASE("an exception passes through error::run") { CHECK_THROWS_AS(run(error<int>::run(throws())), std::runtime_error); }

TEST_CASE("the order of the handlers decides whether the state survives an error")
{
  auto const kept = run(state<int>::run(error<int>::run(put_then_raise()), 0));
  CHECK(kept.value == std::unexpected{1});
  CHECK(kept.state == 10);

  auto const dropped = run(error<int>::run(state<int>::run(put_then_raise(), 0)));
  REQUIRE_FALSE(dropped.has_value());
  CHECK(dropped.error() == 1);
}
