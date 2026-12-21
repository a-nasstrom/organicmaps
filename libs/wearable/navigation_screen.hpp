#pragma once

namespace wearable::screen
{
// What the watch screens show over the map while following, and when: one rule for both watches, each screen only
// draws it (docs/WEARABLES_PLAN_C.md, task 3A).

// The next turn is told in full, in the panel under the clock, from this near on: some half a minute before it at the
// usual pace (our choice, as Wear OS had it); farther its small sign with the distance, and the map stays seen.
double constexpr kCloseTurnWalkMeters = 60;
double constexpr kCloseTurnBicycleMeters = 150;
// The voice told the turn ("in 250 m turn left", or the first instruction at the start): the panel stays this long
// however far the turn is, so that what was heard is seen.
double constexpr kTurnToldSeconds = 8;
// A notice of passing (a place ahead came near, the sunset) never takes the panel's place over a turn this near.
double constexpr kNoticeTurnMeters = 150;

double GetCloseTurnMeters(bool isBicycle);

// The turn panel instead of the turn's small sign. secondsSinceTold is the time since the voice told this turn,
// negative when it did not.
bool IsTurnPanelDue(double metersToTurn, bool isBicycle, double secondsSinceTold);

// A notice of passing may show instead of the next turn: the turn is far, or there is none (a negative distance).
bool MayNoticeOverTurn(double metersToTurn);
}  // namespace wearable::screen
