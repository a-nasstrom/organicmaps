# Wearables: before the apps go to the stores

The place to start from when the owner says "let us upload" (their words of 2026-12-31: this must not get lost). What only
the owner can do is marked **owner**. The full list with the reasons, of 2026-12-19:
[08_engineering_release.md](wearables_review/08_engineering_release.md), section 6 and ENG-01 to ENG-04.

## 1. Own identity, first of all

The project carries the identity of Organic Maps: the Apple team `9Z6432XD7L` and `app.organicmaps*` everywhere. Nothing can be
signed or uploaded with it from another account, and the name and the icon are a trademark. So, before anything else:

- [ ] **owner:** the name and the icon of the app.
- [ ] **owner:** a paid Apple Developer account; a Google Play Console account.
- [ ] One place for the Apple team and the prefix of the ids (an xcconfig); the phone, its widget, the watch and the watch's
      extension take theirs from it. `WKCompanionAppBundleIdentifier` of the watch follows the phone's id.
- [ ] Android: an own `appId` (`android/build.gradle`), one for the phone and the watch, and **one release key for both**, else they do
      not find each other. The key and its passwords stay with the owner, out of git.
- [ ] **owner:** the maps. Both watches and the phone download from the servers of Organic Maps: their consent or own hosting.

## 2. Apple: what has to exist in the developer account

The project signs automatically: with an own team and own ids Xcode makes these itself, when the owner is signed in there.

| What | Now in the project | Needs |
|---|---|---|
| The phone app | `app.organicmaps` | as upstream |
| The phone's widget | `app.organicmaps.widgetextension` | as upstream |
| The watch app | `app.organicmaps.watchkitapp` | HealthKit, the app group |
| **The extension of the watch: the marks of the face and the card** | step 7.4 of the plan, being made; under the watch app's id | the app group |
| **The app group**, through which the watch app tells the extension of the outing | step 7.4, being made | on both the watch app and its extension |

- [ ] The two new ones (bold) are in none of the upload scripts: `xcode/fastlane/Fastfile` and `iphone/upload_to_appstore.sh` know the
      phone and its widget only, not even the watch app.
- [ ] An icon of the watch app: without one the upload is refused.
- [ ] `PrivacyInfo.xcprivacy` for the watch app and for the extension (the phone has its own).
- [ ] The watch app's Release makes no dSYM (`DEBUG_INFORMATION_FORMAT` in `xcode/common.xcconfig`): a crash report could not be read.
- [ ] TestFlight before the store: also the way to try navigation without Health on somebody's Apple Watch (item 8.2 of
      [WEARABLES_PLAN_H.md](WEARABLES_PLAN_H.md)).

## 3. Google Play

- [ ] The watch's APK goes to the Wear OS track of the same app; its version code is the phone's times 10 plus 1, so they never meet.
- [ ] The declarations: health data (heart rate, Health Connect), the foreground services (location, health, data sync), the location.
- [ ] The release of the phone app has no link to the watch yet: it is only in the Google debug and beta builds (`android/app/build.gradle`).
- [ ] The tile and the marks of the face need nothing in the console; their previews are in the APK.
- [x] The code of the Wear OS app is shrunk (2026-12-30).

## 4. For both

- [ ] One check of everything: Always On, a square watch, the languages, a real Samsung.
- [ ] The privacy policy (location, heart rate, health data), the listing, screenshots with made-up data.
