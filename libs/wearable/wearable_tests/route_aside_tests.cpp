#include "testing/testing.hpp"

#include "wearable/route_aside.hpp"

#include <memory>
#include <optional>

namespace route_aside_tests
{
// Only moved, as a guidance along its route.
using Aside = wearable::RouteAside<std::unique_ptr<int>>;

UNIT_TEST(RouteAside_BackWhenTheOtherDoesNotCome)
{
  Aside aside;
  aside.Put(std::make_unique<int>(1));
  auto const back = aside.TakeBack();
  TEST(back, ());
  TEST_EQUAL(**back, 1, ());
  TEST(!aside.TakeBack(), ("Once"));
}

UNIT_TEST(RouteAside_GoesWhenTheOtherIsThere)
{
  Aside aside;
  aside.Put(std::make_unique<int>(1));
  aside.Drop();
  TEST(!aside.TakeBack(), ());
  aside.Put(std::make_unique<int>(2));
  TEST_EQUAL(**aside.TakeBack(), 2, ());
}

// Built, but another was asked for before it was shown: the route planned is still the first one.
UNIT_TEST(RouteAside_StaysThroughSeveralAskedFor)
{
  Aside aside;
  aside.Put(std::make_unique<int>(1));
  aside.Put(std::make_unique<int>(2));
  aside.Put({});
  TEST_EQUAL(**aside.TakeBack(), 1, ());
}

UNIT_TEST(RouteAside_NoneWithoutARoutePlanned)
{
  Aside aside;
  aside.Put({});
  TEST(!aside.TakeBack(), ());
}
}  // namespace route_aside_tests
