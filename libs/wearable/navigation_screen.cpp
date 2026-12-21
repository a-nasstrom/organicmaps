#include "wearable/navigation_screen.hpp"

namespace wearable::screen
{
double GetCloseTurnMeters(bool isBicycle)
{
  return isBicycle ? kCloseTurnBicycleMeters : kCloseTurnWalkMeters;
}

bool IsTurnPanelDue(double metersToTurn, bool isBicycle, double secondsSinceTold)
{
  if (secondsSinceTold >= 0 && secondsSinceTold < kTurnToldSeconds)
    return true;
  return metersToTurn <= GetCloseTurnMeters(isBicycle);
}

bool MayNoticeOverTurn(double metersToTurn)
{
  return metersToTurn < 0 || metersToTurn > kNoticeTurnMeters;
}
}  // namespace wearable::screen
