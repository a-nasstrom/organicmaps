#pragma once

#include "testing/testing.hpp"

#include <string>
#include <vector>

// The compass of the position button as both watches' bridges ask it (watch_bridge_tests.mm, wear_bridge_tests.cpp).
namespace compass_cases
{
struct Case
{
  double m_north;
  int m_side;
  int m_turn;
};

// A turn of the wrist, each asked with what the one before left shown, -1 at first.
std::vector<Case> const kTurn = {{-10, 0, 350}, {-27, 0, 335},  {-28, 1, 335}, {-18, 1, 340}, {-17, 0, 340},
                                 {-90, 2, 270}, {-179, 4, 180}, {181, 4, 180}, {-315, 7, 45}, {4, 0, 5}};

template <typename Side, typename Turn>
void Test(std::string const & who, Side const & getSide, Turn const & getTurn)
{
  int side = -1, turn = -1;
  for (auto const & c : kTurn)
  {
    side = getSide(c.m_north, side);
    turn = getTurn(c.m_north, turn);
    TEST_EQUAL(side, c.m_side, (who, c.m_north));
    TEST_EQUAL(turn, c.m_turn, (who, c.m_north));
  }
}
}  // namespace compass_cases
