#include <yk/effectpp.hpp>

namespace {

yk::effectpp::eff<int, yk::effectpp::state<int>> increment()
{
  int const value = co_yield yk::effectpp::state<int>::get{};
  co_yield yk::effectpp::state<int>::put{value + 1};
  co_return value;
}

}  // namespace

int main()
{
  auto const result = yk::effectpp::run(yk::effectpp::state<int>::run(increment(), 1));
  return result.value == 1 && result.state == 2 ? 0 : 1;
}
