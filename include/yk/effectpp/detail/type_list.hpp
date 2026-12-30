#ifndef YK_EFFECTPP_DETAIL_TYPE_LIST_HPP
#define YK_EFFECTPP_DETAIL_TYPE_LIST_HPP

#include <algorithm>
#include <type_traits>

namespace yk::effectpp::detail {

constexpr std::size_t difference(std::size_t a, std::size_t b)
{
  auto res = std::ranges::minmax(a, b);
  return res.max - res.min;
}

template<class... Ts>
struct type_list;

template<class... Ts>
struct type_list {
  static constexpr std::size_t size = sizeof...(Ts);
};

template<class TL1, class TL2>
struct type_list_concat {};

template<class... Ts, class... Us>
struct type_list_concat<type_list<Ts...>, type_list<Us...>> {
  using type = type_list<Ts..., Us...>;
};

template<class TL1, class TL2>
using type_list_concat_t = typename type_list_concat<TL1, TL2>::type;

template<class T, class TL>
struct type_list_prepend {};

template<class T, class... Ts>
struct type_list_prepend<T, type_list<Ts...>> {
  using type = type_list<T, Ts...>;
};

template<class T, class TL>
using type_list_prepend_t = typename type_list_prepend<T, TL>::type;

template<class TL1, class TL2, template<class, class> class Comp>
struct type_list_merge {};

template<class TL1, class TL2, template<class, class> class Comp>
using type_list_merge_t = typename type_list_merge<TL1, TL2, Comp>::type;

template<template<class, class> class Comp>
struct type_list_merge<type_list<>, type_list<>, Comp> {
  using type = type_list<>;
};

template<class TL, template<class, class> class Comp>
struct type_list_merge<TL, type_list<>, Comp> {
  using type = TL;
};

template<class TL, template<class, class> class Comp>
struct type_list_merge<type_list<>, TL, Comp> {
  using type = TL;
};

template<class T, class... Ts, class U, class... Us, template<class, class> class Comp>
struct type_list_merge<type_list<T, Ts...>, type_list<U, Us...>, Comp> {
  using type = std::conditional_t<
      Comp<T, U>::value, type_list_prepend_t<T, type_list_merge_t<type_list<Ts...>, type_list<U, Us...>, Comp>>,
      type_list_prepend_t<U, type_list_merge_t<type_list<T, Ts...>, type_list<Us...>, Comp>>>;
};

template<class Former, class Latter>
struct type_list_split_result {
  using former = Former;
  using latter = Latter;
};

template<class Former, class Latter>
struct type_list_split_impl : type_list_split_result<Former, Latter> {};

template<class... Formers, class LatterHead, class... LatterRests>
struct type_list_split_impl<type_list<Formers...>, type_list<LatterHead, LatterRests...>>
    : std::conditional_t<
          (difference(sizeof...(Formers), 1 + sizeof...(LatterRests)) <= 1),
          type_list_split_result<type_list<Formers...>, type_list<LatterHead, LatterRests...>>,
          type_list_split_impl<type_list<Formers..., LatterHead>, type_list<LatterRests...>>> {};

template<class TL>
struct type_list_split : type_list_split_impl<type_list<>, TL> {};

template<class TL, template<class, class> class Comp>
struct type_list_sort : type_list_merge<
                            typename type_list_sort<typename type_list_split<TL>::former, Comp>::type,
                            typename type_list_sort<typename type_list_split<TL>::latter, Comp>::type, Comp> {};

template<template<class, class> class Comp>
struct type_list_sort<type_list<>, Comp> {
  using type = type_list<>;
};

template<class T, template<class, class> class Comp>
struct type_list_sort<type_list<T>, Comp> {
  using type = type_list<T>;
};

template<class TL, template<class, class> class Comp>
using type_list_sort_t = typename type_list_sort<TL, Comp>::type;

template<class T, class... Ts>
struct is_in : std::disjunction<std::is_same<T, Ts>...> {};

template<class T, class... Ts>
inline constexpr bool is_in_v = is_in<T, Ts...>::value;

template<class TL, class Uniqued = type_list<>>
struct type_list_unique;

template<class Uniqued>
struct type_list_unique<type_list<>, Uniqued> {
  using type = Uniqued;
};

template<class T, class... Ts, class... Us>
struct type_list_unique<type_list<T, Ts...>, type_list<Us...>> : std::conditional_t<
                                                                     is_in_v<T, Us...>,                                       //
                                                                     type_list_unique<type_list<Ts...>, type_list<Us...>>,    //
                                                                     type_list_unique<type_list<Ts...>, type_list<Us..., T>>  //
                                                                     > {};

template<class TL>
using type_list_unique_t = typename type_list_unique<TL>::type;

template<class TL, class T>
struct type_list_remove;

template<class T>
struct type_list_remove<type_list<>, T> {
  using type = type_list<>;
};

template<class U, class... Us, class T>
struct type_list_remove<type_list<U, Us...>, T> {
  using type = type_list_prepend_t<U, typename type_list_remove<type_list<Us...>, T>::type>;
};

template<class T, class... Us>
struct type_list_remove<type_list<T, Us...>, T> {
  using type = typename type_list_remove<type_list<Us...>, T>::type;
};

template<class TL, class T>
using type_list_remove_t = typename type_list_remove<TL, T>::type;

template<class T, class U>
struct type_order_less {
  static constexpr bool value = std::type_order<T, U>::value < 0;
};

template<class... Ts>
using type_set = type_list_sort_t<type_list_unique_t<type_list<Ts...>>, type_order_less>;

}  // namespace yk::effectpp::detail

#endif  // YK_EFFECTPP_DETAIL_TYPE_LIST_HPP
