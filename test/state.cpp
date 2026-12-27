#include <yk/effectpp.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <type_traits>

using namespace yk::effectpp;

namespace {

eff<int, state<int>> increment()
{
  int const before = co_yield state<int>::get{};
  co_yield state<int>::put{before + 1};
  co_return before;
}

eff<void, state<int>> increment_twice()
{
  co_await increment();
  co_await increment();
}

eff<std::string, state<int>, state<std::string>> describe()
{
  int const count = co_await increment();
  std::string text = co_yield state<std::string>::get{};
  text += std::to_string(count);
  co_yield state<std::string>::put{text};
  co_return text;
}

template<class R>
concept has_value = requires(R result) { result.value; };

}  // namespace

TEST_CASE("state::run returns the value and the final state")
{
  auto const [value, final_state] = run(state<int>::run(increment(), 41));
  CHECK(value == 41);
  CHECK(final_state == 42);
  STATIC_REQUIRE(std::is_same_v<decltype(state<int>::run(increment(), 0)), eff<state_result<int, int>>>);
}

TEST_CASE("state::run of a void computation returns only the final state")
{
  auto const result = run(state<int>::run(increment_twice(), 5));
  CHECK(result.state == 7);
  STATIC_REQUIRE(std::is_same_v<decltype(result), state_result<void, int> const>);
  STATIC_REQUIRE(has_value<state_result<int, int>>);
  STATIC_REQUIRE_FALSE(has_value<state_result<void, int>>);
}

TEST_CASE("states of different types are distinct effects")
{
  STATIC_REQUIRE(std::is_same_v<decltype(state<int>::run(describe(), 0)), eff<state_result<std::string, int>, state<std::string>>>);
  STATIC_REQUIRE(std::is_same_v<decltype(state<std::string>::run(describe(), "")), eff<state_result<std::string, std::string>, state<int>>>);

  auto const [inner, text] = run(state<std::string>::run(state<int>::run(describe(), 3), "n="));
  CHECK(inner.value == "n=3");
  CHECK(inner.state == 4);
  CHECK(text == "n=3");
}
