#include <yk/effectpp.hpp>

#include <catch2/catch_test_macros.hpp>

#include "is_all_same.hpp"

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
