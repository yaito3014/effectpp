#include <yk/effectpp.hpp>

#include <catch2/catch_test_macros.hpp>

#include <concepts>
#include <optional>
#include <stdexcept>
#include <string>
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
  using operations = operation_list<next>;
};

struct failure {
  struct fail {
    using result_type = void;
  };
  using operations = operation_list<fail>;
};

struct vector_logger {
  std::vector<std::string>* lines;
  void operator()(logger::info info) const { lines->push_back(std::move(info.message)); }
};

struct counting {
  int value = 0;
  int operator()(counter::next) { return value++; }
};

struct logged_counting {
  int value = 0;

  eff<int, logger> operator()(counter::next)
  {
    co_yield logger::info{"next " + std::to_string(value)};
    co_return value++;
  }
};

struct pure_counting {
  int value = 0;

  eff<int> operator()(counter::next) { co_return value++; }
};

struct shifted_counting {
  eff<int, counter> operator()(counter::next) const { co_return (co_yield counter::next{}) + 100; }
};

struct stateful_counting {
  eff<int, state<int>> operator()(counter::next) const
  {
    int const value = co_yield state<int>::get{};
    co_yield state<int>::put{value + 1};
    co_return value;
  }
};

eff<void, logger> log_twice(std::string message)
{
  co_yield logger::info{message};
  co_yield logger::info{std::move(message)};
}

struct prefixing_logger {
  eff<void, logger> operator()(logger::info info) const { return log_twice("> " + std::move(info.message)); }
};

struct throwing_counting {
  eff<int> operator()(counter::next) const
  {
    throw std::runtime_error{"clause"};
    co_return 0;
  }
};

struct throwing_before_start {
  eff<int> operator()(counter::next) const { throw std::runtime_error{"clause"}; }
};

struct failing_counting {
  eff<int, failure> operator()(counter::next) const
  {
    co_yield failure::fail{};
    co_return 0;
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

struct announcing_counting {
  using requirements = effect_list<logger>;

  template<class C>
  C operator()(counter::next, resumption<int, C> k) const
  {
    co_yield logger::info{"asked"};
    co_return co_await std::move(k).resume(7);
  }
};

struct wrong_awaited_result {
  eff<std::string> operator()(counter::next) const { co_return std::string{}; }
};

struct malformed_requirements {
  using requirements = logger;

  int operator()(counter::next) const { return 0; }
};

struct destruction_flag {
  bool* destroyed;
  explicit destruction_flag(bool& flag) noexcept : destroyed(&flag) {}
  destruction_flag(destruction_flag const&) = delete;
  destruction_flag& operator=(destruction_flag const&) = delete;
  ~destruction_flag() { *destroyed = true; }
};

eff<int, counter> take_two()
{
  int const first = co_yield counter::next{};
  int const second = co_yield counter::next{};
  co_return first * 10 + second;
}

eff<int, counter, logger> take_and_log()
{
  int const value = co_yield counter::next{};
  co_yield logger::info{"body " + std::to_string(value)};
  co_return value;
}

eff<int, counter> take_or_recover()
{
  try {
    co_return co_yield counter::next{};
  } catch (std::runtime_error const&) {
    co_return -1;
  }
}

eff<int, counter> take_holding(bool& destroyed)
{
  destruction_flag const local{destroyed};
  co_return co_yield counter::next{};
}

eff<void, logger> greet() { co_yield logger::info{"hello"}; }

}  // namespace

TEST_CASE("a clause returning a computation is awaited where the operation is performed")
{
  CHECK(run(handle<counter>(take_two(), pure_counting{})) == 1);
  CHECK(run(handle<counter>(take_two(), pure_counting{.value = 3})) == 34);
}

TEST_CASE("the effects of a clause are added to the row of handle")
{
  STATIC_REQUIRE(std::same_as<decltype(handle<counter>(take_two(), pure_counting{})), eff<int>>);
  STATIC_REQUIRE(std::same_as<decltype(handle<counter>(take_two(), logged_counting{})), eff<int, logger>>);
  STATIC_REQUIRE(std::same_as<decltype(handle<counter>(take_and_log(), logged_counting{})), eff<int, logger>>);
  STATIC_REQUIRE(std::same_as<decltype(handle<counter>(take_two(), shifted_counting{})), eff<int, counter>>);
  STATIC_REQUIRE(std::same_as<decltype(handle<counter>(take_two(), stateful_counting{})), eff<int, state<int>>>);
}

TEST_CASE("a clause performs its effects through the handlers outside handle")
{
  std::vector<std::string> lines;
  CHECK(run(handle<logger>(handle<counter>(take_two(), logged_counting{}), vector_logger{&lines})) == 1);
  CHECK(lines == std::vector<std::string>{"next 0", "next 1"});

  lines.clear();
  CHECK(run(handle<logger>(handle<counter>(take_and_log(), logged_counting{.value = 4}), vector_logger{&lines})) == 4);
  CHECK(lines == std::vector<std::string>{"next 4", "body 4"});
}

TEST_CASE("a clause may return a computation that awaits others")
{
  std::vector<std::string> lines;
  run(handle<logger>(handle<logger>(greet(), prefixing_logger{}), vector_logger{&lines}));
  CHECK(lines == std::vector<std::string>{"> hello", "> hello"});
}

TEST_CASE("a clause may perform the effect it handles, which reaches the next handler out")
{
  CHECK(run(handle<counter>(handle<counter>(take_two(), shifted_counting{}), counting{.value = 1})) == 1112);
}

TEST_CASE("a clause may use a bundled effect")
{
  auto const result = run(state<int>::run(handle<counter>(take_two(), stateful_counting{}), 5));
  CHECK(result.value == 56);
  CHECK(result.state == 7);
}

TEST_CASE("an exception thrown by an awaited clause is thrown where the operation is performed")
{
  CHECK(run(handle<counter>(take_or_recover(), throwing_counting{})) == -1);
  CHECK(run(handle<counter>(take_or_recover(), throwing_before_start{})) == -1);
  CHECK_THROWS_AS(run(handle<counter>(take_two(), throwing_counting{})), std::runtime_error);
}

TEST_CASE("aborting from inside an awaited clause destroys the computation that performed the operation")
{
  bool destroyed = false;
  CHECK(run(handle<failure>(handle<counter>(take_holding(destroyed), failing_counting{}), to_optional{})) == std::nullopt);
  CHECK(destroyed);
}

TEST_CASE("a handler declares the effects its resumption clauses perform")
{
  STATIC_REQUIRE(std::same_as<decltype(handle<counter>(take_two(), announcing_counting{})), eff<int, logger>>);

  std::vector<std::string> lines;
  CHECK(run(handle<logger>(handle<counter>(take_two(), announcing_counting{}), vector_logger{&lines})) == 77);
  CHECK(lines == std::vector<std::string>{"asked", "asked"});
}

TEST_CASE("declared requirements must be an effect_list")
{
  STATIC_REQUIRE(handler_for<announcing_counting, counter, eff<int, counter>>);
  STATIC_REQUIRE_FALSE(handler_for<malformed_requirements, counter, eff<int, counter>>);
}

TEST_CASE("an awaited clause must produce the result of its operation")
{
  STATIC_REQUIRE(handler_for<pure_counting, counter, eff<int, counter>>);
  STATIC_REQUIRE(handler_for<logged_counting, counter, eff<int, counter>>);
  STATIC_REQUIRE_FALSE(handler_for<wrong_awaited_result, counter, eff<int, counter>>);
}
