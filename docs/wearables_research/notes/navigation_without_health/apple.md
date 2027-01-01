# Apple: что сказано о фоне, вибрации и голосе на часах

Выписки к [navigation_without_health.md](../../navigation_without_health.md), собраны 30 декабря 2026 года. Пересказ
своими словами, дословно только короткие фразы в кавычках. Страницы читались через их JSON: к адресу
`https://developer.apple.com/tutorials/data/documentation/` добавить путь страницы и `.json`.

## Документация и SDK

| Источник | Что сказано | К чему это ведёт |
|---|---|---|
| [`WKInterfaceDevice.play(_:)`](https://developer.apple.com/documentation/watchkit/wkinterfacedevice/play(_:)) | в `background` и `inactive` вызов ничего не делает; исключение только у приложения с активной тренировкой | против вибрации без тренировки |
| там же | два вызова подряд: первый сигнал останавливается, новый не раньше чем через 100 мс; во время сигнала Health не снимает пульс | сигналы нельзя накладывать |
| [`navigationLeftTurn`](https://developer.apple.com/documentation/watchkit/wkhaptictype/navigationleftturn), [`navigationGenericManeuver`](https://developer.apple.com/documentation/watchkit/wkhaptictype/navigationgenericmaneuver) | доступны, только когда идёт «continuous background location session» | за вибрацию без тренировки |
| `WKInterfaceDevice.h`, SDK watchOS 27.3, строки 26–29 | три навигационных типа: «while the app has an active navigation session running», с watchOS 7.0 | то же, и слово «навигация» вместо «тренировка» |
| там же, строка 106 | водная блокировка разрешена при «active workout or location session» | геолокация для системы такая же полноправная сессия |
| [Enabling background sessions](https://developer.apple.com/documentation/watchkit/enabling-background-sessions) | аудио, геолокация и тренировка держат приложение в фоне; начинать надо с экрана; подъём руки возвращает приложение | карта при подъёме руки будет и без тренировки |
| [Running workout sessions](https://developer.apple.com/documentation/healthkit/running-workout-sessions) | любая тренировка снимает пульс с высокой частотой; со звуком **или вибрацией** нужен ещё и режим Audio; короткий звук в фоне вне тренировки недопустим | пульс включён всегда; режим Audio нужен и ради вибрации |
| [Playing background audio](https://developer.apple.com/documentation/watchkit/playing-background-audio) | долгий звук в фоне идёт только через Bluetooth | голос без тренировки через динамик не получить |
| [Extended runtime sessions](https://developer.apple.com/documentation/watchkit/using-extended-runtime-sessions) | четыре вида: забота о себе, осознанность, физиотерапия, будильник; выбирать по назначению | для навигации не подходит |
| [CLBackgroundActivitySession](https://developer.apple.com/documentation/corelocation/clbackgroundactivitysession-3mzv3) | держит приложение с доступом «при использовании» в фоне ради геолокации | основа пробной сборки |

## Форум Apple: прочитано только в выдаче поиска

Сами страницы отвечали 429 (слишком много запросов), авторы ответов не установлены. Перечитать целиком.

- [651385](https://developer.apple.com/forums/thread/651385): с Bluetooth-наушниками приложение в фоне может только
  звучать, вибрация есть лишь на экране; так и задумано, даже при тренировке. То же в
  [67133](https://developer.apple.com/forums/thread/67133) и [74455](https://developer.apple.com/forums/thread/74455).
- [39672](https://developer.apple.com/forums/thread/39672), [52630](https://developer.apple.com/forums/thread/52630):
  вибрация в фоне только при тренировке. Обе ветки старше навигационных сигналов watchOS 7.
- [772780](https://developer.apple.com/forums/thread/772780): без фоновой сессии вибрация пропадает, когда руку опустили.
- [821905](https://developer.apple.com/forums/thread/821905): звуковые подсказки в фоне. Не прочитано.

Не открылись и страницы поддержки [Ride with GPS](https://support.ridewithgps.com/hc/en-us/articles/4419025011611-Apple-Watch)
и [komoot](https://support.komoot.com/hc/en-us/articles/360023107432-Use-komoot-on-your-Apple-Watch): нужен ли им доступ
к Health и что бывает рядом с чужой тренировкой. О новых правилах в watchOS 26 и 27 поиск ничего не дал.
