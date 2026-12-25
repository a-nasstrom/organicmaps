#include "wearable/start_countdown.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <sstream>

namespace wearable::start_countdown
{
bool IsNeeded(bool isOn, bool isByUser, bool isOutingRunning)
{
  return isOn && isByUser && !isOutingRunning;
}

Step GetStep(double seconds, int shownNumber)
{
  if (seconds >= kFirstNumber)
    return {0, 0, Tap::Strong, 0};
  seconds = std::max(seconds, 0.0);
  auto const passed = static_cast<int>(seconds);
  int const number = kFirstNumber - passed;
  return {number, static_cast<double>(number) / kFirstNumber, number == shownNumber ? Tap::None : Tap::Light,
          passed + 1 - seconds};
}

std::string DebugPrint(Tap tap)
{
  switch (tap)
  {
  case Tap::None: return "None";
  case Tap::Light: return "Light";
  case Tap::Strong: return "Strong";
  }
  UNREACHABLE();
}

std::string DebugPrint(Step const & step)
{
  std::ostringstream out;
  out << "Step [" << step.m_number << ", ring " << step.m_ringShare << ", " << DebugPrint(step.m_tap) << ", next in "
      << step.m_nextSeconds << " s]";
  return out.str();
}
}  // namespace wearable::start_countdown
