# Called from C++ by name (ReleaseRulesTest compares them with src/main/cpp). The names of native methods and of their
# classes are kept by the Android plugin's default rules, the strings found by name in res/raw/keep.xml.
-keep class app.organicmaps.wear.core.WearStrings {
    public static java.lang.String localizedType(java.lang.String);
    public static java.lang.String localizedString(java.lang.String);
    public static java.lang.String numberSeparators(java.lang.String);
}
-keep interface app.organicmaps.wear.core.WearMapNative$TextMeasurer { long measure(java.lang.String, float); }
-keep interface app.organicmaps.wear.core.WearMapNative$SearchListener { void onResults(byte[], boolean); }
-keep interface app.organicmaps.wear.core.RouterNative$Progress { void onProgress(double); }

# Room: keep no-arg constructors for generated _Impl classes (room-runtime:2.6.1 rule is insufficient for R8 full mode).
# WorkManager opens its generated database.
-keep class * extends androidx.room.RoomDatabase { <init>(); }

# As the phone's Google build: our names stay readable in logs and stack traces, only third-party code is obfuscated.
-keepnames,allowoptimization class app.organicmaps.** { *; }
