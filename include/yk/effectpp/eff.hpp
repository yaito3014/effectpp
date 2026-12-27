#ifndef YK_EFFECTPP_EFF_HPP
#define YK_EFFECTPP_EFF_HPP

#include <yk/effectpp/detail/type_list.hpp>

namespace yk::effectpp {

namespace detail {

template<class T, class EffSet>
class eff_impl {};

}  // namespace detail

template<class T, class... Effs>
using eff = detail::eff_impl<T, detail::type_set<Effs...>>;

}  // namespace yk::effectpp

#endif  // YK_EFFECTPP_EFF_HPP
