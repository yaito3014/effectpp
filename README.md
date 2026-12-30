# effectpp

An effect system for C++ built on coroutines. A computation is a coroutine
returning `eff<T, Effs...>`. It performs an operation of an effect in its row
with `co_yield`, and a handler installed with `handle<E>` decides what the
operation does.

The library is experimental (version 0.1.0) and its interface may change.

## Requirements

- C++26 with `std::type_order`. GCC 16 is the only released compiler the tests
  pass on; Clang 22 (with libstdc++ or libc++) and MSVC 2026 do not provide
  `std::type_order` yet.
- CMake 3.30 or newer when building with GCC: earlier versions do not know
  `cxx_std_26` for it.

The library is header-only. Everything is in namespace `yk::effectpp` and
available through `<yk/effectpp.hpp>`. The examples below assume
`using namespace yk::effectpp;`.

## Installation

Install the library and find it as a package:

```sh
cmake -B build -DYK_EFFECTPP_BUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX=<prefix>
cmake --build build
cmake --install build
```

```cmake
find_package(yk_effectpp 0.1 REQUIRED)

target_link_libraries(my_target PRIVATE yk_effectpp::yk_effectpp)
```

Configure the consuming project with `-DCMAKE_PREFIX_PATH=<prefix>` when the
prefix is not a default one. While the version is 0.x, a request matches only
the same minor version.

The same target is available without installing, through `add_subdirectory`
or `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(
    yk_effectpp
    GIT_REPOSITORY https://github.com/yaito3014/effectpp
    GIT_TAG main
)
FetchContent_MakeAvailable(yk_effectpp)

target_link_libraries(my_target PRIVATE yk_effectpp::yk_effectpp)
```

## Quick start

`state<S>` is a bundled effect. `co_yield` performs an operation and gives its
result, `co_await` runs a sub-computation whose effects are a subset of the
caller's, and `run` executes a computation that has no effects left.

```cpp
#include <yk/effectpp.hpp>

#include <print>

using namespace yk::effectpp;

eff<int, state<int>> next_id()
{
  int const id = co_yield state<int>::get{};
  co_yield state<int>::put{id + 1};
  co_return id;
}

eff<int, state<int>> two_ids()
{
  int const first = co_await next_id();
  int const second = co_await next_id();
  co_return first * 10 + second;
}

int main()
{
  auto const ids = run(state<int>::run(two_ids(), 4));
  std::println("{} {}", ids.value, ids.state);  // 45 6
}
```

`state<int>::run(computation, initial)` handles the effect and returns a
`state_result` with the value of the computation and the final state.

## Errors

`error<E>` is the other bundled effect. `raise` ends the computation, and
`error<E>::run` gives a `std::expected` with either the value or the error.

```cpp
eff<int, error<std::string>> divide(int const a, int const b)
{
  if (b == 0) co_yield error<std::string>::raise{"division by zero"};
  co_return a / b;
}

std::expected<int, std::string> const quotient = run(error<std::string>::run(divide(6, 3)));  // 2
std::expected<int, std::string> const failed = run(error<std::string>::run(divide(6, 0)));    // "division by zero"
```

Errors of different types are different effects, so a computation lists each
one it can raise and each is handled on its own. C++ exceptions are separate:
they pass through `error<E>::run`.

When a computation also uses `state<S>`, the order of the handlers decides
what an error does to the state:

- `state<S>::run(error<E>::run(computation), initial)` keeps the state as it
  was when the error was raised.
- `error<E>::run(state<S>::run(computation, initial))` discards it.

## Defining an effect and a handler

An effect is a type that lists its operations. An operation is a type with a
`result_type`, and its members are the arguments.

```cpp
struct logger {
  struct info {
    using result_type = void;
    std::string message;
  };
  using operations = operation_list<info>;
};
```

A handler is a class with one call operator per operation. A clause that
returns the result type of its operation is called directly where the
operation is performed, with no suspension.

```cpp
struct collect_lines {
  std::vector<std::string>* lines;

  void operator()(logger::info operation) const { lines->push_back(std::move(operation.message)); }
};

eff<int, logger> work()
{
  co_yield logger::info{"starting"};
  co_return 42;
}

std::vector<std::string> lines;
int const answer = run(handle<logger>(work(), collect_lines{&lines}));  // 42, lines == {"starting"}
```

`handle<E>(computation, handler)` removes `E` from the row: here it turns an
`eff<int, logger>` into an `eff<int>`. Handlers are installed one effect at a
time, and the innermost handler of an effect answers. The handler is moved
into the handled computation and destroyed after it; pass `std::ref(handler)`
to keep using a handler object of your own.

## Resumptions

A clause can instead take a `resumption<R, C>`, where `R` is the result type
of the operation and `C` is the type `handle` returns. The resumption is the
rest of the handled computation. It is move-only and can be resumed once.

### Aborting

Destroying the resumption without resuming it destroys the computation, and
the value of the clause becomes the result of `handle`. `on_return` maps the
result of a computation that finishes normally, so that both paths give the
same type. `error<E>` is built this way; the handler here gives a
`std::optional` instead.

```cpp
struct failure {
  struct fail {
    using result_type = void;
  };
  using operations = operation_list<fail>;
};

struct maybe {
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

eff<int, failure> checked_divide(int const a, int const b)
{
  if (b == 0) co_yield failure::fail{};
  co_return a / b;
}

std::optional<int> const ok = run(handle<failure>(checked_divide(6, 3), maybe{}));      // 2
std::optional<int> const failed = run(handle<failure>(checked_divide(6, 0), maybe{}));  // std::nullopt
```

### Resuming

`std::move(k).resume(value)` returns the rest of the computation as a `C`. A
clause can return it as it is, or await it and work on the result.

```cpp
struct asker {
  struct ask {
    using result_type = int;
  };
  using operations = operation_list<ask>;
};

struct answer_then_double {
  template<class C>
  C operator()(asker::ask, resumption<int, C> k) const
  {
    int const result = co_await std::move(k).resume(20);
    co_return result * 2;
  }
};

eff<int, asker> ask_once() { co_return (co_yield asker::ask{}) + 1; }

int const doubled = run(handle<asker>(ask_once(), answer_then_double{}));  // (20 + 1) * 2 == 42
```

A clause that always resumes at once is better written as a direct clause:
each `resume` costs a coroutine frame, and a direct clause costs a function
call.

### Resuming later

A resumption can leave its clause and be resumed afterwards, which turns a
computation into a generator.

```cpp
struct producer {
  struct yield {
    using result_type = void;
    int value;
  };
  using operations = operation_list<yield>;
};

struct step {
  std::optional<int> value;
  std::optional<resumption<void, eff<step>>> rest;
};

struct stepping {
  step on_return() const { return {}; }

  eff<step> operator()(producer::yield yielded, resumption<void, eff<step>> k) const { co_return step{yielded.value, std::move(k)}; }
};

eff<void, producer> count_to(int const n)
{
  for (int i = 1; i <= n; ++i) co_yield producer::yield{i};
}

for (step current = run(handle<producer>(count_to(3), stepping{})); current.value; current = run(std::move(*current.rest).resume())) {
  std::println("{}", *current.value);  // 1, then 2, then 3
}
```

## Handlers that perform effects

A clause may return `eff<R, Req...>`. It is awaited where the operation is
performed, and `Req` is added to the row of the result of `handle`, to be
handled further out.

```cpp
struct counter {
  struct next {
    using result_type = int;
  };
  using operations = operation_list<next>;
};

struct counting_in_state {
  eff<int, state<int>> operator()(counter::next) const
  {
    int const value = co_yield state<int>::get{};
    co_yield state<int>::put{value + 1};
    co_return value;
  }
};

eff<int, counter> two_numbers()
{
  int const first = co_yield counter::next{};
  int const second = co_yield counter::next{};
  co_return first * 10 + second;
}

// handle<counter>(two_numbers(), counting_in_state{}) is an eff<int, state<int>>
auto const counted = run(state<int>::run(handle<counter>(two_numbers(), counting_in_state{}), 5));
// counted.value == 56, counted.state == 7
```

A resumption clause returns the result type of `handle`, so the effects it
performs cannot be read from its signature. A handler names them in a member
type `requirements`.

```cpp
struct announcing {
  using requirements = effect_list<logger>;

  template<class C>
  C operator()(asker::ask, resumption<int, C> k) const
  {
    co_yield logger::info{"asked"};
    co_return co_await std::move(k).resume(7);
  }
};

// handle<asker>(ask_once(), announcing{}) is an eff<int, logger>
int const asked = run(handle<logger>(handle<asker>(ask_once(), announcing{}), collect_lines{&lines}));  // 8
```

## Limits

- A resumption runs at most once: a suspended coroutine frame cannot be
  copied.
- Handlers installed outside a `handle` must still be alive when a resumption
  of that `handle` is resumed. This is not checked.
- `eff<T&>` is not supported.
- `on_return` and `requirements` are not found through
  `std::reference_wrapper`.
- Clauses that return awaitables other than `eff` are not supported.
- If two effects of one row list the same operation type, the first effect in
  the row is chosen without a diagnostic.

## Building the tests

```sh
cmake -G Ninja -B build -DCMAKE_CXX_COMPILER=g++-16
cmake --build build
ctest --test-dir build
```

The tests use Catch2. When `CMAKE_PROJECT_TOP_LEVEL_INCLUDES` is not set,
Catch2 v3.16.1 is fetched during configuration; set it to use a dependency
provider of your own. `YK_EFFECTPP_BUILD_TESTING` turns the tests off.

`test/package/run.cmake` checks the installed package: it installs to a
temporary prefix, then builds and runs a consumer against it.

```sh
cmake -D CPP_CI_PACKAGE_TEST_DIR=<scratch directory> -P test/package/run.cmake
```

## License

MIT. See [LICENSE](LICENSE).
