# Открытые проекты: чем держат фон и как вибрируют

Выписки к [navigation_without_health.md](../../navigation_without_health.md), собраны 30 декабря 2026 года. Код читался,
не собирался. Ссылки ведут на точные коммиты. Чужой код сюда не скопирован: у двух проектов лицензия этого не даёт.

| Проект | Лицензия | Коммит | Фон | Вибрация |
|---|---|---|---|---|
| parchment | Apache-2.0 **с Commons Clause**: продавать нельзя, код не брать | `9bdccec30`, 2026-12-30 | геолокация, тренировки нет | навигационные сигналы на экране, уведомление в фоне |
| Wayfinder | MIT | `3e36c2170`, 2026-11-25 | геолокация и `audio`, тренировки нет | `directionUp`, `directionDown` сериями |
| routetrace | лицензии нет, код не брать | `f49dd271f`, 2026-12-11 | тренировка | навигационные сигналы, в фоне ещё уведомление |
| Footpath | закрытый | [руководство](https://footpathapp.com/user-guide/apple-watch/) | видимо, тренировка; есть режим «рядом с другой» | в этом режиме уведомления и голос |

## parchment: ближе всего к нашей задаче

- [`GuideLocation.swift`](https://github.com/alexwohlbruck/parchment/blob/9bdccec3002a524d03e351adbb47fee6ed1df9d0/ios/ParchmentWatch/services/guidance/GuideLocation.swift):
  `allowsBackgroundLocationUpdates` вместе с `CLBackgroundActivitySession` на время поездки.
- [`WatchCues.swift`](https://github.com/alexwohlbruck/parchment/blob/9bdccec3002a524d03e351adbb47fee6ed1df9d0/ios/ParchmentKit/lib/watch/WatchCues.swift):
  выбор пути. Состояния `active` и `inactive` (рука опущена, приложение впереди) — сигнал; `background` — уведомление, и
  только о повороте, выходе и финише. Подготовка к повороту — `navigationGenericManeuver`, а не `click`.
- [`WatchNotifications.swift`](https://github.com/alexwohlbruck/parchment/blob/9bdccec3002a524d03e351adbb47fee6ed1df9d0/ios/ParchmentWatch/services/WatchNotifications.swift):
  уведомление срочное, со звуком, каждое заменяет прошлое. Разрешение спрашивают в начале поездки.
- [`31-watch.md`](https://github.com/alexwohlbruck/parchment/blob/9bdccec3002a524d03e351adbb47fee6ed1df9d0/docs/native/features/31-watch.md),
  строки 799, 1366, 1391, 1408–1420. «Spike S2»: дойдёт ли вибрация из фоновой геолокации. Открыт, на часах не
  пробовали. Их ошибка, которую стоит обойти: с опущенной рукой слали уведомление, а приложение, которое впереди,
  его не показывает, и не было ни звука, ни вибрации.

Стоит заглянуть в проект ещё раз перед проверкой на часах: он живой, и ответ на «S2» может там появиться раньше.

## Wayfinder

[`LocationService.swift`](https://github.com/GagnDeep/google-maps-for-apple-watch/blob/3e36c2170c4c45af9960822a3d3dd6df17378dbd/Wayfinder/Core/LocationService.swift),
строки 46–64, и [`Guidance.swift`](https://github.com/GagnDeep/google-maps-for-apple-watch/blob/3e36c2170c4c45af9960822a3d3dd6df17378dbd/Wayfinder/Core/Guidance.swift).
В README обещано ведение с опущенной рукой на фоновой геолокации. Навигационные сигналы не используются, а для остальных
Apple исключения не обещает. Демо снято на симуляторе. В README есть строка «tested on Apple Watch SE 3 and Series 11
(simulator)»: SE 3 мог быть настоящим. **Зацепка:** спросить автора, чувствовал ли он сигналы с опущенной рукой.

## routetrace

[`RouteNotificationService.swift`](https://github.com/djui/routetrace/blob/f49dd271f1cadca236e107665f4e1205ed70e12d/RouteTrace/WatchApp/Sources/RouteTraceWatch/Services/RouteNotificationService.swift):
главный канал — вибрация внутри тренировки, уведомление добавляет текст, когда приложение в фоне. Полезная мысль: после
сигнала поворота 8 секунд не играть сигналы о пульсе, чтобы они не слились.
