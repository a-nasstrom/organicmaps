# Always On / ambient в навигаторах и тренировочных приложениях на часах

Дата: 2026-12-14. Пометка **[?]** означает, что утверждение не подтверждено первоисточником
(взято из пересказа, поисковой выдачи, единичного отзыва или выведено нами).

## 1. watchOS: правила обновления в Always On (AO)

### Частота
- Приложение без сессии (frontmost, inactive): «до одного раза в минуту». С активной сессией
  (workout, audio), которая даёт непрерывный runtime: «до одного раза в секунду», без долей секунды.
  WWDC21 «What's new in watchOS 8»: https://developer.apple.com/videos/play/wwdc2021/10002/
- То же в документации: приложения с фоновым runtime получают cadence `.seconds`, frontmost
  inactive получают `.minutes`, но короткие «всплески» `.seconds` система даёт, «если возможно»
  (пример: яйцеварка, ExplicitTimelineSchedule — раз в минуту, а последнюю минуту раз в секунду).
  «Updating watchOS apps with timelines»:
  https://developer.apple.com/documentation/watchos-apps/updating-watchos-apps-with-timelines
- Если расписание чаще текущей cadence, система его троттлит до cadence; обновление может быть
  отложено «в зависимости от состояния системы». (там же)
- DTS (2025): в AO приложение с workout-сессией обновляется «примерно раз в секунду»; таймер
  0,5 с не успевает, 1 с и реже успевает. https://developer.apple.com/forums/thread/812421
- DTS (2026): даже с TimelineView watchOS может давать cadence медленнее 1 Гц, когда экран
  притушен; API, запрещающего затемнение, нет (намеренно).
  https://developer.apple.com/forums/thread/857704

### Рисуются ли изменения состояния вне дат TimelineView
- Документация утверждает: в AO приложениям с фоновой сессией TimelineView «может быть не нужен»,
  любые изменения продолжают обновлять интерфейс, но «примерно раз в секунду».
  https://developer.apple.com/documentation/watchos-apps/updating-watchos-apps-with-timelines
- Практика расходится: на watchOS 9 workout-приложение без TimelineView обновлялось в AO раз в
  минуту; помогла обёртка в TimelineView с интервалом 1 с (сообщение пользователя, Apple попросила
  feedback). https://developer.apple.com/forums/thread/712064
- WorkOutDoors: в watchOS 10.4 AO перестал обновляться при опущенной руке, в 10.5 у части
  пользователей починилось; разработчик пишет, что для живых данных в AO нужен TimelineView.
  Тред MacRumors (страница не открылась, 403, цитаты по поисковой выдаче) **[?]**:
  https://forums.macrumors.com/threads/workoutdoors-new-workout-features.2134687/
- Наше наблюдение в симуляторе (рендер только на датах TimelineView) совпадает с практикой, а не
  с документацией. Вывод: на «неявные» перерисовки по изменению `@Observable` в AO не полагаться;
  всё, что должно меняться, класть внутрь TimelineView. На устройстве проверить отдельно **[?]**.

### Предрендер
- «Система может запрашивать view до 5 минут вперёд»; в AO расписание переходит в режим
  `.lowFrequency`, cadence падает, «система может пакетно подгружать будущие обновления».
  Контент надо строить из `context.date`, а не из текущего времени.
  https://developer.apple.com/documentation/watchos-apps/updating-watchos-apps-with-timelines
- WWDC21 «What's new in SwiftUI»: в AO TimelineView «может заранее подготовить отображение view
  на будущие даты», и они показываются «без вывода приложения из фона».
  https://developer.apple.com/videos/play/wwdc2021/10018/
- Следствие (наш вывод) **[?]**: заранее отрисованный кадр берёт состояние модели на момент
  предрендера. Значения, которые нельзя вычислить из даты (расстояние до поворота, статус
  «сошёл с маршрута»), в предрендеренных кадрах могут быть устаревшими. Время (ETA, «осталось
  N мин») лучше выражать через дату: Text со стилем `.relative`/`.timer`/`.offset` система
  обновляет в AO сама. https://developer.apple.com/documentation/watchos-apps/designing-your-app-for-the-always-on-state

### Пример Apple (WWDC21 «Build a workout app for Apple Watch»)
- `MetricsTimelineSchedule`: в режиме `.lowFrequency` интервал **1 с**, в `.normal` 1/30 с.
  `ElapsedTimeView(showSubseconds: context.cadence == .live)`: в AO доли секунды скрыты.
  Индикатор страниц TabView скрыт при `isLuminanceReduced`, при входе в AO показывается экран
  метрик. «Приложения с активной workout-сессией могут обновляться в AO максимум раз в секунду».
  https://developer.apple.com/videos/play/wwdc2021/10009/
- Ответ на вопрос «использует ли пример Apple 1 с в AO»: да.

### Энергия и рекомендованный контент
- Яркость в AO система выбирает по доле светящихся пикселей; можно заменять крупные заливки
  контурами, приглушать или убирать второстепенное (`isLuminanceReduced`). В фоне: остановить
  анимации и показать конечный кадр, убрать обновления чаще секунды; по `context.cadence`
  скрывать доли секунды (`.seconds`) и секунды (`.minutes`).
  https://developer.apple.com/documentation/watchos-apps/designing-your-app-for-the-always-on-state
- Переход в AO не должен перестраивать UI; приглушать неважное; анимации возвращать в
  начальный или покойный кадр. https://developer.apple.com/videos/play/wwdc2021/10002/
- HIG: держать важное читаемым, неважное приглушать; сохранять раскладку (интерактивный элемент
  переводить в вид «недоступен», а не удалять); в AO обновления «редкие и неброские» (пример:
  спорт-приложение обновляет только счёт, без поминутной ленты событий); движение плавно
  заканчивать. Цифр частоты и энергии в HIG нет.
  https://developer.apple.com/design/human-interface-guidelines/always-on
- Конкретных чисел расхода (сколько стоит 1 Гц против 1/мин) Apple публично не даёт **[?]**.
- Железо: LTPO3 (Series 10+, Ultra 3) обновляет AO раз в секунду вместо раза в минуту и экономнее
  на низких частотах (циферблаты с секундной стрелкой).
  https://www.macrumors.com/2024/10/24/iphone-get-apple-watch-series-10-efficient-display/ ;
  поддержка: на Series 10+/Ultra 3+ «информация обновляется чаще при опущенной руке»
  https://support.apple.com/en-gb/105074
- AO нет на Apple Watch SE и Series 4 и старше: экран просто гаснет.
  https://developer.apple.com/documentation/watchos-apps/designing-your-app-for-the-always-on-state

### Хаптика и пробуждение экрана
- `WKInterfaceDevice.play(_:)` в фоне запрещён, исключение только для приложений с активной
  workout-сессией (DTS, 2025). Без сессии при опущенной руке звук и хаптика молчат.
  https://developer.apple.com/forums/thread/772780
- Публичного API, чтобы «разбудить» или осветлить экран, нет; DTS: «нет API, которое не даёт
  Apple Watch затемняться». https://developer.apple.com/forums/thread/857704
- Frontmost-приложение получает уведомления через `willPresent` (система не показывает баннер)
  и может ответить хаптикой и обновлением UI. Workout-приложения ведут себя похоже на frontmost.
  https://developer.apple.com/documentation/watchkit/taking-advantage-of-frontmost-app-state
- Будит ли экран локальное уведомление во время своей workout-сессии: не нашли **[?]**. На практике
  пользователь после хаптики поднимает руку, и приложение сразу становится active с живым
  рендером (там же: при подъёме руки система активирует frontmost-приложение).

## 2. Что показывают приложения при притушенном экране (публичные источники)

- **Apple Maps (watch)**: официального описания AO нет. Отзыв 2022 (Series 5): расстояние до
  поворота скрыто, пока не повернёшь запястье **[?]** https://discussions.apple.com/thread/253545486
  (сейчас редирект). Отзыв про watchOS 26: при взгляде расстояние до поворота «замерло» и
  чередуется с «---» **[?]** https://discussions.apple.com/thread/256136559 (по выдаче). Повороты:
  звуки «tock tick» (право) и «tick tock» (лево) плюс вибрация.
  https://support.apple.com/guide/watch/apdea7480950/watchos
- **Apple Workout**: в AO показывает притушенные метрики, обновление раз в секунду, без долей
  секунды. https://developer.apple.com/documentation/watchos-apps/designing-your-app-for-the-always-on-state ;
  https://the5krunner.com/2021/06/14/always-on-sports-displays-get-clever-on-gps-watches/
  Следования по маршруту в самом Workout нет (только Maps или сторонние приложения), Backtrack
  живёт в Compass. https://www.techradar.com/health-fitness/smartwatches/stravas-finally-given-apple-watch-users-a-workoutdoors-style-feature-theyve-been-missing-in-the-workout-app-for-years
  Описания AO-экрана Backtrack не нашли **[?]**.
- **Google Maps (Wear OS)**: с 2023 в ambient показывает следующий манёвр крупно, а не
  размытый экран с часами; при опущенной руке остаётся карта или список.
  https://9to5google.com/2023/02/11/google-maps-wear-os-3-aod/ Частота не указана.
- **komoot (Wear OS)**: в AO переключается на упрощённую карту «для экономии энергии», полная
  карта возвращается при пробуждении. https://www.bike-magazin.de/en/workshop/bike-computer/komoot-on-your-smartwatch-new-app-for-wear-os-android/
  Apple Watch (2026): мелкие подсказки поворотов внизу, про AO ничего.
  https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/
- **WorkOutDoors**: с 5.1 (2023) поддерживает AO, «метрики видны при опущенной руке»; отдельная
  хаптика для левого и правого поворота (6.4); при сходе компас на ближайшую точку маршрута.
  https://apps.apple.com/ca/app/workoutdoors/id1241909999 Приложение дополнительно притемняет
  AO, это настраивается **[?]** (MacRumors по выдаче). Ultra 2: после подъёма руки 1–2 с видны
  старые данные **[?]** (отзыв в App Store по выдаче).
- **Footpath**: в руководстве про AO ничего; повороты приходят интерактивными уведомлениями и
  звуком, когда активно другое workout-приложение. https://footpathapp.com/user-guide/apple-watch/
- **Strava**: маршруты и навигация на Apple Watch (beta с 2026-01), про AO-экран данных нет **[?]**.
  https://www.macrumors.com/2026/01/26/strava-apple-watch-app-route-navigation/
- **Garmin**: в Edge Battery Saver есть «Hide Map», подсказки поворотов при этом «всё равно
  появляются», это ближе всего к нашему решению.
  https://www8.garmin.com/manuals-apac/webhelp/edge850/EN-SG/GUID-5F6F2077-F8EF-4BCB-B175-410E22F68B34-5687.html
  AMOLED-часы: AOD снижает яркость и убирает фон, заметно режет батарею (Instinct Crossover:
  14 → 5 дней) https://www.androidauthority.com/garmin-mip-displays-oled-battery-life-3732186/ ;
  поведение экрана в активности зависит от приложения (форум) **[?]**.
- **Suunto**: при «always on» в активности экран притушен, карта уменьшена до подъёма руки;
  модератор: это не баг, а экономия батареи.
  https://forum.suunto.com/topic/10837/always-on-setting-during-activity-cycling/16
- **OsmAnd**: нативного приложения для часов нет; на старом Android Wear были только
  уведомления с подсказками. https://www.github.com/osmandapp/OsmAnd/discussions/18502 ;
  https://groups.google.com/g/osmand/c/cJoykG6CzZw

## 3. Wear OS: ambient

- Два состояния: Interactive и Ambient; ambient-рендер собственного UI называется «ambiactive».
  На Wear OS 6+ приложения с targetSdk 36 always-on по умолчанию, обновления «могут быть всего
  раз в минуту». `AmbientTickEffect` или `onUpdateAmbient` вызывается «обычно раз в минуту».
  https://developer.android.com/training/wearables/always-on
- Рекомендации (там же): ≥85% экрана чёрного (≤15% светящихся пикселей); только самое важное;
  контуры вместо заливок; часто меняющиеся данные (секундомер, пульс, дистанция) в ambient
  устаревают, их заменять на `--`; убрать все анимации и прогресс-бары, которым нужен частый
  апдейт; сохранять раскладку; всегда показывать время (TimeText обновляется раз в минуту);
  `isLowBitAmbientSupported` означает без антиалиасинга и градиентов; `isBurnInProtectionRequired`
  означает, что система сама сдвигает контент: без сплошного белого, отступ ≥10 px от края.
- Чтобы не вернуться на циферблат: Ongoing Activity (Wear OS 5+) или Live Update (Wear OS 7+);
  `keepScreenOn` работает как wakelock, использовать «с крайней осторожностью». Пример
  workout-приложения из этой же страницы: ambient-раскладка плюс Ongoing Activity на время
  тренировки. Для Ongoing Activity есть `CATEGORY_NAVIGATION`; навигаторам советуют показывать
  ETA, пункт назначения или способ передвижения.
  https://developer.android.com/training/wearables/design/ongoing-activities
- Health Services: в ambient «не обновляйте дисплей тренировки», потому что данные батчатся;
  показывайте актуальные данные или пустой экран. При выключенном экране доставка реже
  (до ~150 с), при взгляде на экран пачка приходит сразу; `BatchingMode` позволяет чаще, но с
  предупреждением о батарее.
  https://developer.android.com/health-and-fitness/guides/health-services/active-data
  Вывод **[?]**: для ведения по маршруту в ambient нельзя полагаться на локацию из ExerciseClient,
  нужен свой поток локации в foreground service (так делает GlanceMap, см. ниже).
- Чаще раза в минуту: старый образец AlwaysOnKotlin обновлял ambient раз в 10 с через
  `AlarmManager.setExact(RTC_WAKEUP)` (корутины не будят процессор); комментарий: если хватает 60 с,
  используйте `onUpdateAmbient()`. Образец удалён из репозитория в 2024-05 («removes Always On»).
  https://github.com/android/wear-os-samples/blob/988bd322a8347ac161b9c85ec356dfa1745ebf8c/AlwaysOnKotlin/compose/src/main/java/com/example/android/wearable/wear/alwayson/MainActivity.kt
  (`AMBIENT_INTERVAL = 10 s` в `AlwaysOnApp.kt` там же)
- Карты: Maps SDK в ambient рисует упрощённую малоцветную карту.
  https://developers.google.com/maps/documentation/android/wear

## 4. Открытый код

- **android/health-samples ExerciseSampleCompose**: `rememberAmbientModeManager()` (нужен Wear SDK
  33.3, иначе в ambient не показывается) в `app/MainActivity.kt`; `Modifier.ambientGray` (масштаб
  0,9 и grayscale) и `ambientBlank` в `presentation/ambient/AmbientUI.kt`; пульс показывается как
  `--` в ambient (`presentation/component/HRText.kt`), секунды в длительности тоже `--`
  (`presentation/component/FormattingUtils.kt`). Своего таймера обновлений в ambient нет.
  https://github.com/android/health-samples/tree/main/health-services/ExerciseSampleCompose
- **GlanceMap** (Wear OS, офлайн-навигация, ★20): в ambient вместо карты и навигации
  `AmbientScreen` с одними часами на чёрном, сдвиг от выгорания и low-bit вариант
  (`presentation/features/navigate/screen/AmbientScreen.kt`, `NavigateScreen.kt`: `if (isAmbient)
  { AmbientScreen(...); return }`). Ведение продолжается в фоне: настройка «turn-by-turn GPS in
  ambient» (по умолчанию вкл.), общий ambient-интервал GPS 60 с (диапазон 1–120 с)
  (`data/repository/SettingsRepository.kt`), отдельные причины `GUIDANCE_AMBIENT` в политике
  локации; `AmbientLifecycleObserver` в `presentation/WearAmbientState.kt`.
  https://github.com/GlanceMap/GlanceMap
- **trailwatch** (watchOS, GPX-хайкинг, ★0): в AO или Low Power карта упрощается («рисовать
  только то, по чему идёшь»), кнопки скрываются при `isLuminanceReduced`; TimelineView нет,
  карта перерисовывается на каждый fix (`WatchApp/Hike/TrailMapView.swift`,
  `WatchApp/Hike/HikeMapView.swift`). https://github.com/georgevgs/trailwatch
- Открытых watchOS-навигаторов с продуманным AO-расписанием не нашли; поиск по GitHub
  (`isLuminanceReduced`, `mode == .lowFrequency`) дал в основном не-навигационные проекты.

## 5. Рекомендации для нас (вывод из источников выше, **[?]** где не проверено на устройстве)

1. **Всё, что меняется в AO, держать внутри TimelineView** и строить из модели плюс
   `context.date`. На неявные перерисовки по изменению состояния не рассчитывать (документация
   обещает ~1 Гц для сессий, практика и наш симулятор показывают обратное).
2. **Cadence.** У нас HKWorkoutSession, значит доступен `.seconds`. Своё `TimelineSchedule` по образцу
   `MetricsTimelineSchedule`:
   - `.normal`: как сейчас (живой экран);
   - `.lowFrequency`: 1 с, когда до манёвра ≤ ~30–60 с ходу (или ≤ N м) и когда статус не
     «следую» (сошёл, перестраиваю, развернитесь); иначе редкие записи (например, 10–15 с) **[?]**.
   Чисто «раз в минуту» вдали от поворота опасно: сход с маршрута появится на экране с задержкой
   до минуты (хаптика при этом сработает сразу).
3. **Переключение расписания по состоянию** работает, только если body перерисовался (новый
   schedule берётся при новом рендере). Внутри `entries(from:mode:)` можно читать модель (до
   какой точки нужны частые записи), но из-за предрендера на ~5 минут вперёд записи на основе
   старого состояния уже могут быть подготовлены **[?]**. Самый надёжный и простой вариант:
   в AO при активной навигации 1 с (как пример Apple), а экономить на содержимом (тёмный фон,
   мало пикселей, без анимаций). Сравнить 1 с и смешанное расписание по энергии на устройстве
   (Xcode Energy Organizer / Instruments) **[?]**.
4. **Быстрый показ смены статуса без ежесекундных перерисовок** гарантировать нельзя: API для
   пробуждения экрана нет. Опора на хаптику (в workout-сессии разрешена в фоне): пользователь
   поднимает руку, приложение становится active и рисует сразу.
5. **Формат.** В AO без секунд и долей: «осталось 12 мин» (округлять вверх; при `.minutes` только
   минуты), ETA как время на часах или через Text с датой (система обновит сама). Расстояние до
   поворота округлять крупнее (например, 10/50/100 м), чтобы цифра менялась редко и не врала
   между обновлениями **[?]**. Состояния (сход, перестройка) не анимировать: статичный знак плюс
   текст.
6. **Вид**: в AO только знак манёвра, расстояние, улица и остаток; кнопки скрыть или показать
   как неактивные; заливки заменить контурами; держать ~≤15% светящихся пикселей (норма Wear OS,
   у Apple принцип тот же: яркость по доле светящихся пикселей); раскладку не перестраивать.
7. **Wear OS (потом)**: ambient-экран той же структуры; Ongoing Activity
   (`CATEGORY_NAVIGATION`) или Live Update; своя локация в foreground service, не из батчей
   ExerciseClient; перерисовка на `AmbientTickEffect` плюс внеочередная по событию ведения
   (AlarmManager или по приходу fix, как в AlwaysOnKotlin и GlanceMap); burn-in и low-bit по флагам.
