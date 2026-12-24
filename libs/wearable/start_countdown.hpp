#pragma once

#include <cstdint>
#include <string>

namespace wearable::start_countdown
{
// 3, 2, 1 before an outing: the time to lower the arm and to get the first position. The platforms warm the sensors
// up as it begins, draw the numbers and tap; the outing begins at zero, with the wrist down too.

int constexpr kFirstNumber = 3;

// Only the start of an outing by the user (a recording, Go) is counted down to, and with the setting on; not what goes
// on: a route taken during an outing, the way back, a route handed over or recovered.
bool IsNeeded(bool isOn, bool isByUser, bool isOutingRunning);

enum class Tap : uint8_t
{
  None,
  // A number.
  Light,
  // The start.
  Strong,
};

struct Step
{
  bool operator==(Step const &) const = default;

  // To show, 0: the outing begins.
  int m_number = 0;
  // Of the ring around the number, from 1 at the first one.
  double m_ringShare = 0;
  Tap m_tap = Tap::None;
  // Until the next step, 0 at the start.
  double m_nextSeconds = 0;
};

// These seconds after the beginning, by a clock that counts in sleep; infinity for a start at once, by a tap on the
// screen. `shownNumber` is the one shown before, 0 for none: each is tapped once, however late or early the platform's
// timer.
Step GetStep(double seconds, int shownNumber);

std::string DebugPrint(Tap tap);
std::string DebugPrint(Step const & step);
}  // namespace wearable::start_countdown
