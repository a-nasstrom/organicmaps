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
| **The extension of the watch: the marks of the face and the card** | `app.organicmaps.watchkitapp.widgets` | the app group, its only right |
| **The app group**, through which the watch app tells the extension of the outing | `group.app.organicmaps.watchkitapp` | on both the watch app and its extension |

The Debug ones have `app.organicmaps.debug` in place of `app.organicmaps`. Where they are set, for another prefix and team: `WATCH_APP_BUNDLE_ID`,
`IPHONE_APP_BUNDLE_ID` and `DEVELOPMENT_TEAM` of `Watch.xcodeproj`, the rest follows ([WEARABLES.md](WEARABLES.md#builds)).

- [ ] The two new ones (bold) are in none of the upload scripts: `xcode/fastlane/Fastfile` and `iphone/upload_to_appstore.sh` know the
      phone and its widget only, not even the watch app.
- [ ] An icon of the watch app: without one the upload is refused. Moved here by the owner on 2026-12-31; sketches first.
- [ ] `PrivacyInfo.xcprivacy` for the watch app (the phone and the watch's extension have their own); the group's defaults are one of its reasons.
- [x] The dSYM of the watch app and its extension in Release, to read crash reports (2027-01-01).
- [ ] TestFlight before the store: also the way to try navigation without Health on somebody's Apple Watch (item 8.2 of
      [WEARABLES_PLAN_H.md](WEARABLES_PLAN_H.md)).

## 3. Google Play

- [ ] The watch's APK goes to the Wear OS track of the same app; its version code is the phone's times 10 plus 1, so they never meet.
- [ ] The declarations: health data (heart rate, Health Connect), the foreground services (location, health, data sync), the location.
- [ ] The link to the watch in the phone's Google release: in the build since the updates of Organic Maps (U1, branch `wearables-upstream-2612`), with the
      permissions of Health Connect; try it once in a signed release, phone and watch signed with the same key.
- [ ] The store description (86 languages, `android/app/src/fdroid/play/listings`) says of the watch only "directions from the phone": tell what our app does.
- [ ] The tile and the marks of the face need nothing in the console; their previews are in the APK.
- [x] The code of the Wear OS app is shrunk (2026-12-30).

## 4. For both

- [ ] One check of everything (moved here by the owner on 2026-12-31): Always On, a square watch, the languages, a real Samsung.
- [ ] "Show on watch" with real pairs: a Samsung watch (its companion app on the phone is another one than the emulator's: does our map open at the
      start) and, when there is one, an Apple Watch: its tile in the Smart Stack, the tap on the wrist before a turn, whether the iPhone
      sounds then too, "Hide on watch".
- [ ] The privacy policy (location, heart rate, health data), the listing, screenshots with made-up data.
