#pragma once

#include "platform/platform.hpp"

#include <jni.h>

#include <string>

namespace wear
{
// The parts of Platform that the phone app implements over its JNI layer (android/sdk/.../AndroidPlatform.cpp),
// without that layer: the watch app has no map::Framework, no GUI thread of the core and no downloads yet.
class WearPlatform : public Platform
{
public:
  static WearPlatform & Instance();

  // Resources are read from the APK, as on the phone; maps and settings live in the app's directories.
  void Initialize(std::string const & apkPath, std::string const & writableDir, std::string const & tmpDir,
                  std::string const & languageTag);

  // As in the names of the translations: "en", "zh-Hant".
  std::string const & Language() const { return m_language; }

private:
  std::string m_language = "en";
};

// Also finds WearStrings, which names the map's types in the app's language from its resources.
bool SetJavaVM(JavaVM * vm, JNIEnv * env);
JavaVM * GetJavaVM();
// The thread's JNI environment; a native thread, as the search engine's, is attached until it ends.
JNIEnv * GetAttachedEnv();
}  // namespace wear
