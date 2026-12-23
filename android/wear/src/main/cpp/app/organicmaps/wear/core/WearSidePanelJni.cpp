#include "wearable/screen_lists.hpp"
#include "wearable/side_panel.hpp"

#include "platform/measurement_utils.hpp"

#include "base/assert.hpp"

#include <jni.h>

#include <cmath>
#include <limits>
#include <optional>
#include <vector>

// The side panel, the cards and the notices of an outing (wearable/side_panel.hpp, GetCards), for SidePanelNative.kt:
// arrays in the layouts named there, unknown values NaN both ways.
namespace side_panel_jni
{
using namespace wearable;
using namespace wearable::screen;

jsize constexpr kInputSize = 24;
jsize constexpr kPanelSize = 15;

std::optional<double> Known(double value)
{
  return std::isnan(value) ? std::nullopt : std::optional<double>(value);
}

double OrNan(std::optional<double> const & value)
{
  return value.value_or(std::numeric_limits<double>::quiet_NaN());
}

jintArray ToArray(JNIEnv * env, std::vector<jint> const & values)
{
  auto const size = static_cast<jsize>(values.size());
  auto const array = env->NewIntArray(size);
  env->SetIntArrayRegion(array, 0, size, values.data());
  return array;
}
}  // namespace side_panel_jni

extern "C"
{
// What Kotlin's enums and layouts follow by number: the cards, the notices, the states, the accent's modes, the
// metrics, the values of the input and of the panel.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeSizes(JNIEnv * env, jclass)
{
  using namespace side_panel_jni;
  return ToArray(env, {static_cast<jint>(Card::Lap) + 1, static_cast<jint>(Notice::PlaceAhead) + 1,
                       static_cast<jint>(OutingState::AutoPaused) + 1, static_cast<jint>(AccentMode::Never) + 1,
                       static_cast<jint>(Metric::Count), kInputSize, kPanelSize});
}

JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativePanel(JNIEnv * env, jclass,
                                                                                          jdoubleArray values)
{
  using namespace side_panel_jni;
  CHECK_EQUAL(env->GetArrayLength(values), kInputSize, ());
  jdouble v[kInputSize];
  env->GetDoubleArrayRegion(values, 0, kInputSize, v);

  SidePanelInput input;
  input.m_kind = static_cast<WorkoutKind>(v[0]);
  input.m_screen = {v[1], v[2], v[3] != 0};
  input.m_accentMode = static_cast<AccentMode>(v[4]);
  input.m_heartRate = Known(v[5]);
  input.m_metersDone = Known(v[6]);
  input.m_ascent = Known(v[7]);
  input.m_averageSpeed = Known(v[8]);
  input.m_isPositionLost = v[9] != 0;
  input.m_isPausedByUser = v[10] != 0;
  input.m_isAutoPaused = v[11] != 0;
  input.m_isRecording = v[22] != 0;
  if (v[12] != 0)
  {
    auto & route = input.m_route.emplace();
    route.m_metersToTurn = Known(v[13]);
    route.m_isTurnFinish = v[23] != 0;
    route.m_isTurnDue = v[14] != 0;
    route.m_isOffRoute = v[15] != 0;
    route.m_isWrongWay = v[16] != 0;
    route.m_isOnApproach = v[17] != 0;
    route.m_metersLeft = Known(v[18]);
    route.m_ascentLeft = Known(v[19]);
    route.m_arrivalSeconds = Known(v[20]);
    route.m_completion = Known(v[21]);
  }

  auto const panel = GetSidePanel(input);
  auto const & turn = panel.m_turn;
  auto const & lines = panel.m_lines;
  double const nan = OrNan({});
  auto const metric = [&](size_t i) { return i < lines.size() ? static_cast<double>(lines[i].m_metric) : nan; };
  auto const value = [&](size_t i) { return i < lines.size() ? OrNan(lines[i].m_value) : nan; };
  jdouble const result[kPanelSize] = {static_cast<double>(panel.m_state),
                                      OrNan(panel.m_heartRate),
                                      turn ? turn->m_meters : nan,
                                      turn && turn->m_isEmphasised ? 1.0 : 0.0,
                                      static_cast<double>(panel.m_main.m_metric),
                                      OrNan(panel.m_main.m_value),
                                      metric(0),
                                      value(0),
                                      panel.m_isToStart ? 1.0 : 0.0,
                                      OrNan(panel.m_progress),
                                      panel.m_share,
                                      panel.m_isMainDimmed ? 1.0 : 0.0,
                                      turn && turn->m_isDistanceShown ? 1.0 : 0.0,
                                      metric(1),
                                      value(1)};
  auto const array = env->NewDoubleArray(kPanelSize);
  env->SetDoubleArrayRegion(array, 0, kPanelSize, result);
  return array;
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeSpeedText(JNIEnv * env, jclass,
                                                                                         jdouble metersPerSecond)
{
  return env->NewStringUTF(
      wearable::screen::GetSpeedText(metersPerSecond, measurement_utils::GetMeasurementUnits()).c_str());
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeArrivalText(JNIEnv * env, jclass,
                                                                                           jlong arrivalSeconds,
                                                                                           jint utcOffsetSeconds,
                                                                                           jboolean is24Hours)
{
  return env->NewStringUTF(
      wearable::screen::GetArrivalText(static_cast<time_t>(arrivalSeconds), utcOffsetSeconds, is24Hours).c_str());
}

// The cards of a session (SessionNative's), 0 before there is one.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeCards(JNIEnv * env, jclass,
                                                                                       jlong session, jint backSetting,
                                                                                       jboolean countsLaps)
{
  using namespace side_panel_jni;
  std::vector<jint> cards;
  for (auto const & [card, isEnabled] :
       GetCards(reinterpret_cast<WorkoutSession const *>(session), static_cast<BackSetting>(backSetting), countsLaps))
    cards.insert(cards.end(), {static_cast<jint>(card), isEnabled ? 1 : 0});
  return ToArray(env, cards);
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeNotice(JNIEnv * env, jclass,
                                                                                   jintArray waiting,
                                                                                   jdouble metersToTurn,
                                                                                   jboolean isTurnEmphasised)
{
  using namespace side_panel_jni;
  std::vector<jint> numbers(env->GetArrayLength(waiting));
  env->GetIntArrayRegion(waiting, 0, static_cast<jsize>(numbers.size()), numbers.data());
  std::vector<Notice> notices;
  for (auto const number : numbers)
    notices.push_back(static_cast<Notice>(number));
  std::optional<SidePanel::Turn> turn;
  if (auto const meters = Known(metersToTurn))
    turn = SidePanel::Turn{*meters, static_cast<bool>(isTurnEmphasised)};
  return static_cast<jint>(GetNotice(notices, turn));
}
}  // extern "C"
