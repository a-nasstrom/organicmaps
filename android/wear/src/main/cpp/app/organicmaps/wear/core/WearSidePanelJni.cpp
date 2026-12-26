#include "wearable/look.hpp"
#include "wearable/screen_lists.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/voice_notices.hpp"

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
jsize constexpr kPanelSize = 17;
jsize constexpr kMinimalSize = 7;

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

SidePanelInput ReadInput(JNIEnv * env, jdoubleArray values)
{
  CHECK_EQUAL(env->GetArrayLength(values), kInputSize, ());
  jdouble v[kInputSize];
  env->GetDoubleArrayRegion(values, 0, kInputSize, v);

  SidePanelInput input;
  input.m_isRoundScreen = v[0] != 0;
  input.m_heartRate = Known(v[1]);
  input.m_maxHeartRate = Known(v[2]);
  input.m_metersDone = Known(v[3]);
  input.m_ascent = Known(v[4]);
  input.m_averageSpeed = Known(v[5]);
  input.m_isPositionLost = v[6] != 0;
  input.m_isPauseProvisional = v[7] != 0;
  input.m_isWaitingToResume = v[8] != 0;
  input.m_isPausedByUser = v[9] != 0;
  input.m_isAutoPaused = v[10] != 0;
  input.m_isRecording = v[11] != 0;
  if (v[12] != 0)
  {
    auto & route = input.m_route.emplace();
    route.m_metersToTurn = Known(v[13]);
    route.m_isTurnFinish = v[14] != 0;
    route.m_isTurnDue = v[15] != 0;
    route.m_isOffRoute = v[16] != 0;
    route.m_isWrongWay = v[17] != 0;
    route.m_isOnApproach = v[18] != 0;
    route.m_metersLeft = Known(v[19]);
    route.m_ascentLeft = Known(v[20]);
    route.m_arrivalSeconds = Known(v[21]);
    route.m_completion = Known(v[22]);
    route.m_metersToRoute = Known(v[23]);
  }
  return input;
}
}  // namespace side_panel_jni

extern "C"
{
// What Kotlin's enums and layouts follow by number: the cards, the notices, the states, the
// metrics, the values of the input and of the panel; the minimal panel's form, states and values.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeSizes(JNIEnv * env, jclass)
{
  using namespace side_panel_jni;
  return ToArray(
      env, {static_cast<jint>(Card::Lap) + 1, static_cast<jint>(Notice::PlaceAhead) + 1,
            static_cast<jint>(OutingState::AutoPaused) + 1, static_cast<jint>(Metric::Count), kInputSize, kPanelSize,
            static_cast<jint>(PanelForm::Minimal) + 1, static_cast<jint>(MinimalState::AutoPaused) + 1, kMinimalSize});
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativePanelShow(JNIEnv *, jclass, jint phase,
                                                                                      jboolean isStartingAtOnce,
                                                                                      jboolean isRecording,
                                                                                      jboolean isPhoneGuiding,
                                                                                      jboolean hasCard)
{
  using namespace wearable::screen;
  return static_cast<jint>(GetPanelShow({.m_phase = static_cast<OutingPhase>(phase),
                                         .m_isStartingAtOnce = static_cast<bool>(isStartingAtOnce),
                                         .m_isRecording = static_cast<bool>(isRecording),
                                         .m_isPhoneGuiding = static_cast<bool>(isPhoneGuiding),
                                         .m_hasCard = static_cast<bool>(hasCard)}));
}

JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativePanel(JNIEnv * env, jclass,
                                                                                          jdoubleArray values)
{
  using namespace side_panel_jni;
  auto const panel = GetSidePanel(ReadInput(env, values));
  auto const & turn = panel.m_turn;
  auto const & lines = panel.m_lines;
  double const nan = OrNan({});
  auto const metric = [&](size_t i) { return i < lines.size() ? static_cast<double>(lines[i].m_metric) : nan; };
  auto const value = [&](size_t i) { return i < lines.size() ? OrNan(lines[i].m_value) : nan; };
  jdouble const result[kPanelSize] = {static_cast<double>(panel.m_state),
                                      OrNan(panel.m_heartRate),
                                      panel.m_heartZone ? static_cast<double>(*panel.m_heartZone) : nan,
                                      panel.m_isPositionLostTold ? 1.0 : 0.0,
                                      turn ? turn->m_meters : nan,
                                      turn && turn->m_isEmphasised ? 1.0 : 0.0,
                                      turn && turn->m_isDistanceShown ? 1.0 : 0.0,
                                      static_cast<double>(panel.m_main.m_metric),
                                      OrNan(panel.m_main.m_value),
                                      metric(0),
                                      value(0),
                                      metric(1),
                                      value(1),
                                      panel.m_isToStart ? 1.0 : 0.0,
                                      OrNan(panel.m_progress),
                                      panel.m_share,
                                      OrNan(panel.m_metersToRoute)};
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

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeTurnText(JNIEnv * env, jclass,
                                                                                        jstring locale, jint turn,
                                                                                        jint roundaboutExit)
{
  char const * chars = env->GetStringUTFChars(locale, nullptr);
  auto const text = wearable::VoiceNotices::GetDirectionText(chars, static_cast<routing::turns::CarDirection>(turn),
                                                             static_cast<uint8_t>(roundaboutExit));
  env->ReleaseStringUTFChars(locale, chars);
  return env->NewStringUTF(text.c_str());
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

JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeMinimalPanel(JNIEnv * env, jclass,
                                                                                                 jdoubleArray values,
                                                                                                 jboolean isRerouting)
{
  using namespace side_panel_jni;
  auto const panel = GetMinimalPanel(ReadInput(env, values), isRerouting);
  auto const & turn = panel.m_turn;
  jdouble const result[kMinimalSize] = {static_cast<double>(panel.m_state),
                                        static_cast<double>(panel.m_main.m_metric),
                                        OrNan(panel.m_main.m_value),
                                        turn ? turn->m_meters : OrNan({}),
                                        turn && turn->m_isDistanceShown ? 1.0 : 0.0,
                                        OrNan(panel.m_progress),
                                        panel.m_share};
  auto const array = env->NewDoubleArray(kMinimalSize);
  env->SetDoubleArrayRegion(array, 0, kMinimalSize, result);
  return array;
}

// 0 in the usual state.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeMinimalColor(JNIEnv *, jclass, jint view,
                                                                                         jint state)
{
  auto const & look = wearable::GetLook(static_cast<wearable::View>(view));
  return static_cast<jint>(
      wearable::screen::GetMinimalColor(look, static_cast<wearable::screen::MinimalState>(state)).value_or(0));
}
}  // extern "C"
