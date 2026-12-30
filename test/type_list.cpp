#include <yk/effectpp/detail/type_list.hpp>

#include <catch2/catch_test_macros.hpp>

#include "is_all_same.hpp"

#include <type_traits>

#include <cstdint>

using namespace yk::effectpp::detail;

TEST_CASE("type list split")
{
  {
    using result = type_list_split<type_list<>>;
    STATIC_REQUIRE(std::is_same_v<result::former, type_list<>>);
    STATIC_REQUIRE(std::is_same_v<result::latter, type_list<>>);
  }
  {
    using result = type_list_split<type_list<int>>;
    STATIC_REQUIRE(std::is_same_v<result::former, type_list<>>);
    STATIC_REQUIRE(std::is_same_v<result::latter, type_list<int>>);
  }
  {
    using result = type_list_split<type_list<int, long>>;
    STATIC_REQUIRE(std::is_same_v<result::former, type_list<int>>);
    STATIC_REQUIRE(std::is_same_v<result::latter, type_list<long>>);
  }
  {
    using result = type_list_split<type_list<int, long, float>>;
    STATIC_REQUIRE(std::is_same_v<result::former, type_list<int>>);
    STATIC_REQUIRE(std::is_same_v<result::latter, type_list<long, float>>);
  }
  {
    using result = type_list_split<type_list<int, long, float, double>>;
    STATIC_REQUIRE(std::is_same_v<result::former, type_list<int, long>>);
    STATIC_REQUIRE(std::is_same_v<result::latter, type_list<float, double>>);
  }
}

template<class T, class U>
struct size_comprator {
  static constexpr bool value = sizeof(T) < sizeof(U);
};

TEST_CASE("type list merge")
{
  {
    using result = type_list_merge_t<type_list<>, type_list<>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<>>);
  }
  {
    using result = type_list_merge_t<type_list<std::uint8_t>, type_list<>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t>>);
  }
  {
    using result = type_list_merge_t<type_list<>, type_list<std::uint8_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t>>);
  }
  {
    using result = type_list_merge_t<type_list<std::uint8_t>, type_list<std::uint16_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t>>);
  }
  {
    using result = type_list_merge_t<type_list<std::uint16_t>, type_list<std::uint8_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t>>);
  }
  {
    using result = type_list_merge_t<type_list<std::uint8_t>, type_list<std::uint16_t, std::uint32_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
  {
    using result = type_list_merge_t<type_list<std::uint16_t>, type_list<std::uint8_t, std::uint32_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
}

TEST_CASE("type list sort")
{
  {
    using result = type_list_sort_t<type_list<>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint8_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint8_t, std::uint16_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint16_t, std::uint8_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint8_t, std::uint16_t, std::uint32_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint8_t, std::uint32_t, std::uint16_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint16_t, std::uint8_t, std::uint32_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint16_t, std::uint32_t, std::uint8_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint32_t, std::uint8_t, std::uint16_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
  {
    using result = type_list_sort_t<type_list<std::uint32_t, std::uint16_t, std::uint8_t>, size_comprator>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<std::uint8_t, std::uint16_t, std::uint32_t>>);
  }
}

TEST_CASE("type list unique")
{
  {
    using result = type_list_unique_t<type_list<>>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<>>);
  }
  {
    using result = type_list_unique_t<type_list<int>>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<int>>);
  }
  {
    using result = type_list_unique_t<type_list<int, int>>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<int>>);
  }
  {
    using result = type_list_unique_t<type_list<int, float, int>>;
    STATIC_REQUIRE(std::is_same_v<result, type_list<int, float>>);
  }
}

TEST_CASE("type set")
{
  STATIC_REQUIRE(is_all_same_v<type_set<>>);
  STATIC_REQUIRE(is_all_same_v<type_set<int>>);
  STATIC_REQUIRE(
      is_all_same_v<
          type_set<int, long>,      //
          type_set<long, int>,      //
          type_set<int, int, long>  //
          >
  );
  STATIC_REQUIRE(
      is_all_same_v<
          type_set<int, long, float>,  //
          type_set<int, float, long>,  //
          type_set<long, int, float>,  //
          type_set<long, float, int>,  //
          type_set<float, int, long>,  //
          type_set<float, long, int>   //
          >
  );
}

TEST_CASE("type list remove")
{
  STATIC_REQUIRE(std::is_same_v<type_list_remove_t<type_list<>, int>, type_list<>>);
  STATIC_REQUIRE(std::is_same_v<type_list_remove_t<type_list<int>, int>, type_list<>>);
  STATIC_REQUIRE(std::is_same_v<type_list_remove_t<type_list<int>, long>, type_list<int>>);
  STATIC_REQUIRE(std::is_same_v<type_list_remove_t<type_list<int, long, float>, int>, type_list<long, float>>);
  STATIC_REQUIRE(std::is_same_v<type_list_remove_t<type_list<int, long, float>, long>, type_list<int, float>>);
  STATIC_REQUIRE(std::is_same_v<type_list_remove_t<type_list<int, long, float>, float>, type_list<int, long>>);
}
