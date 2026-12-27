#ifndef YK_EFFECTPP_TEST_IS_ALL_SAME_HPP
#define YK_EFFECTPP_TEST_IS_ALL_SAME_HPP

#include <type_traits>

template<class... Ts>
struct is_all_same;

template<>
struct is_all_same<> {
  static constexpr bool value = true;
};

template<class T, class... Ts>
struct is_all_same<T, Ts...> : std::conjunction<std::is_same<T, Ts>...> {};

template<class... Ts>
inline constexpr bool is_all_same_v = is_all_same<Ts...>::value;

#endif  // YK_EFFECTPP_TEST_IS_ALL_SAME_HPP
