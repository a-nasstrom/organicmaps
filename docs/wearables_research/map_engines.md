# Движки карт для часов: сравнение и идеи для нашего рендерера

Дата: 2026-12-08. Код читался из текущих веток GitHub (`gh api`), наш код взят из ветки `wearables-spike-watchos`.
Отчёт продолжает заметку `research_notes/Энергоэффективность карт на Apple Watch/open_source_engines.md` и не повторяет её. Из неё уже известны размеры кэша mapsforge (AndroidUtil), устройство LabelLayer.md, задержка перерасстановки подписей в VTM (100 мс), период placement в MapLibre (300 мс), ISect2D в Tangram, страница perfopt libosmscout, формат .rd5 BRouter и Bangle openstmap.

Пометки: **[?]** означает, что утверждение в коде не проверено или выведено косвенно. **[проверено]** означает, что константа перепроверена отдельно при составлении отчёта.

---

## 0. Наша архитектура: где тратится CPU

| Место | Что происходит | Файл |
|---|---|---|
| Кэш тайлов | Хранится 24 CGImage по 512×512 в формате XRGB, 4 байта на пиксель, итого около 24 МБ. LRU построен на `std::list`, поэтому `remove` выполняется за O(n). | `iphone/Watch/WatchCoreApi/MWMWatchMap.mm` (`kTileImageCacheSize = 24`) |
| Кадр | На каждый `requestRender` создаётся новый полноэкранный `CGBitmapContext`. В него блитятся все видимые тайлы с поворотом через CTM, рисуются слой пользователя, `PlaceOverlays`, `DrawOverlays` и позиция, затем вызывается `CGBitmapContextCreateImage`. | `MWMWatchMap.mm` `newFrameWithCenter` |
| Планировщик | Схема уже сливает запросы, как в VTM: пока идёт кадр, выставляется флаг `needsRender`, и после него рисуется ровно ещё один кадр. Ограничения частоты кадров нет. | `WatchApp/MapModel.swift` `requestRender` |
| Догрузка тайлов | За один проход рендерится один тайл, после чего кадр собирается заново целиком, вместе с расстановкой подписей. N недостающих тайлов дают N полных сборок кадра. | `MapModel.renderPendingTile`, `MWMWatchMap.renderPendingTile` |
| Жесты | Каждый `DragGesture.onChanged` и каждый шаг колёсика 0.1 (`digitalCrownRotation(by: 0.1)`) вызывают полную сборку кадра. Предыдущий кадр не трансформируется. | `WatchApp/MapScreen.swift` |
| Зум | Зум тайла равен `lround(zoom)`. Дробная часть даётся масштабированием CGImage (`kCGInterpolationMedium`). Пока тайла нет, рисуется родитель до 3 уровней вверх и 4 потомка. | `libs/wearable/wearable_framework.cpp` `GetTileZoom`, `drawFallbackOf` |
| Подписи | В каждом кадре все кандидаты видимых тайлов сортируются заново. Коллизии проверяются линейным списком rect, то есть за O(n²). Гистерезиса и плавного появления нет. | `libs/cpu_render/overlay_placer.cpp` |
| Текст | В каждом кадре для каждой подписи создаются 2 `CTLine` (текст и ореол) плюс `NSString` и `NSAttributedString`. Кэшируются только размеры (`CoreTextMeasurer`, 4096 записей, при переполнении кэш сбрасывается целиком). | `WatchCoreApi/WatchCanvas.mm` `CreateLine`, `DrawText` |
| Позиция и компас | Каждый GPS-фикс и каждый поворот на 3° и больше вызывают полную сборку кадра, потому что позиция рисуется внутрь кадра. | `MapModel.swift` `didUpdateHeading`, `didUpdate` |
| Упрощение | Точка линии отбрасывается, если она ближе 0.25 pt к предыдущей (`kMinPointStep`). Отсечения площадей по размеру нет, если не считать правил drules. | `libs/cpu_render/tile_renderer.cpp` |

Итог: тайлы у нас уже кэшируются хорошо. Всё дорогое происходит на уровне кадра: сборка, расстановка подписей и CoreText повторяются на каждое событие жеста, GPS и компаса.

---

## 1. Сводная таблица

Колонка «Код в Apache-2.0»: «да» означает, что код можно копировать, сохранив уведомление об авторстве. «идеи» означает, что брать можно только подходы, а код копировать нельзя.

| Движок | Язык, лицензия, код в Apache-2.0 | Рендер | Тайлы или кадр, кэш | Подписи | Перерисовка и жесты | Для часов |
|---|---|---|---|---|---|---|
| **libosmscout** | C++, LGPL-2.1+, идеи | CPU: Cairo, AGG, Qt, CoreGraphics (iOS) | Qt-клиент: 200 офлайн-тайлов, вытеснение пачками; плоский рендер холста 1.5× экрана | Битовая маска экрана (1 бит на пиксель), LRU измерений на 4096 | В плоском режиме масштабируется старое изображение; перерисовка не чаще раза в 200 мс | Есть backend на CoreGraphics, самый близкий к нашему |
| **mapsforge** | Java, LGPL-3.0, идеи | CPU (Skia, AWT), RGB565 | 256 px × scale; working set защищён от вытеснения | O(n²) список, но пересчёт только при смене набора тайлов или поворота | FrameBuffer: два битмапа, жест меняет только матрицу; не чаще кадра в 30 мс | Образцовая схема «трансформировать старый кадр» |
| **VTM** | Java, LGPL-3.0, идеи | GPU (GLES2) | `TileManager(map, 100)`, у OSM 150 | O(n²) с пулом объектов; между расстановками последняя расстановка рисуется через матрицу | `RENDERMODE_WHEN_DIRTY`, один кадр плюс флаг ожидания | Только идеи планировщика |
| **Navit** | C, GPL-2.0, идеи | CPU, кадр целиком | Displaylist по 1024 корзинам, без растрового кэша | Только защита от повторов одинакового текста | Сдвиг старого битмапа при `drag_bitmap`; прореживание точек 15 px во время drag; карта перерисовывается, когда курсор выходит за рамку 16 px | Создан для встраиваемых устройств, на одноядерных порциями по 100 объектов |
| **OsmAnd** (legacy и новое ядро) | Java/C++, GPL-3.0, идеи | Legacy: Skia CPU, кадр целиком. Новое ядро: GPU | Кадр рисуется с запасом +w/3, +h/4, два переиспользуемых битмапа | Quadtree глубины 4; в новом ядре расстановка не чаще раза в 1000 мс | Перерисовка только при смене зума, повороте больше 25° или выходе за запас; в режиме экономии 20 fps | Приложения для Wear OS нет, есть Android Auto |
| **MapLibre Native** | C++, BSD-2, да | GPU | Кэш считает тайлы, а не байты (≈11 для экрана часов); освобождение памяти в фоне | Сетка 25 px плюс поля 100 px; кросс-тайловые ID; плавное появление | Рисует только при `needsRepaint`; пресет LowPower 30 fps; Low Power Mode не отслеживает | Только алгоритмы |
| **Tangram ES / tangram-ng** | C++, MIT, да | GPU | LRU с бюджетом в байтах: 16 МБ, 2 воркера | Полная расстановка только при смене вида, набора тайлов или маркеров; приоритет у подписей, видимых в прошлом кадре | `update()` возвращает флаги, перерисовка по требованию | tangram-ng выбирает LOD по площади тайла на экране |
| **Ezu** (reearth/ezu) | Rust, Apache-2.0 (README: MIT OR Apache), да | CPU: tiny-skia, rustybuzz | Только тайлы 512 px; кэш узлов 8 МБ | Детерминированная расстановка в мировых координатах по соседям 3×3, сетка 32 px; подписи впекаются в тайл | Интерактивного цикла нет | Ближайший аналог по задаче (CPU, тайлы 512) |
| **protomaps-leaflet** | TS, BSD-3, да | Canvas2D (CPU) | 64 разобранных тайла данных | Подписи в тайлах; при конфликте перерисовываются только задетые тайлы; 16 тайлов с подписями | Тайлы рисуются от центра наружу, по 3 мс × расстояние | Алгоритм инвалидации подписей |
| **IceNav-v3** | C++ (ESP32), GPL-3.0, идеи | CPU, RGB565 | Спрайт из сетки тайлов; при шаге тайла `memmove`; 48 тайлов данных | Кэш расставленных подписей сдвигается вместе с картой | Во время drag грубый LOD: без заливок и текста, прореживание вдвое сильнее | Самый «часовой» по ограничениям |
| **MVT Tools** | Swift, MIT, да | Нет (кодек MVT/MLT) | – | – | – | Только `.watchOS(.v9)` в Package.swift |
| **MapToy** | Swift, MIT, да | SpriteKit, отдельный `SKShapeNode` на объект | – | – | – | Только macOS; тупиковый подход |
| **OpenHikes** | Swift, MIT, да | Часы: MapKit. Телефон: свой растеризатор MVT на CG | Бюджет памяти: рабочий набор + 128 МБ, не больше 1/8 RAM | Подписи впекаются в тайл и не пересекают край | `onMapCameraChange(.onEnd)` | Бюджет точек маршрута 800 для передачи на часы |
| **WatchMap** (RobertSasak) | Swift, без лицензии, идеи | SwiftUI `Image` + `scaleEffect` | – | – | Drag через `@GestureState`-offset, дробный зум через scaleEffect | Минимальный пример для watchOS |
| **klokkekart** | Swift, AGPL-3.0, идеи | Растровые тайлы | `NSCache` | – | Колёсико с `onIdle:`, во время вращения только масштаб | Точность GPS снижается в inactive |
| **breadcrumb-garmin** | Monkey C, CC BY-NC-SA, идеи | Буфер размером с диагональ | Палитра на 64 цвета | – | Каждый кадр только поворот буфера; полная перерисовка раз в 5 с | Connect IQ |
| **PebbleMaps** | C, без лицензии, идеи | 4-битный буфер | – | – | Старое изображение сдвигается, масштабируется в 2^k раз или поворачивается, телефон досылает только открывшиеся полосы | Pebble |
| **BRouter** | Java, MIT, да | – (маршрутизация) | См. прошлую заметку | – | – | Не рендерер |

На watchOS сторонним приложениям недоступны Metal и OpenGL. GPU-движки (MapLibre, Tangram, VTM, новое ядро OsmAnd) годятся только как источник алгоритмов. GPU на часах доступен только через SwiftUI/Core Animation, то есть через трансформации готовых `Image`, и через SpriteKit **[?]**.

---

## 2. Приёмы по движкам

### 2.1 libosmscout (LGPL-2.1+, только идеи)
- **Кэш измерений текста.** `LabelLayouter` держит LRU на `defaultMeasurementCount=4096` [проверено]. Ключ: текст, размер и параметры переноса. Кэш сбрасывается только при смене шрифта или DPI. [LabelLayouter.h](https://github.com/Framstag/libosmscout/blob/master/libosmscout-map/include/osmscoutmap/LabelLayouter.h)
- **Коллизии через битовую маску экрана.** `ScreenMask` хранит `std::vector<uint64_t>`, 1 бит на пиксель [проверено]. Проверка прямоугольника сводится к AND по строкам, стоимость O(площадь/64) и не зависит от числа уже расставленных подписей. Маски переиспользуются между кадрами. Для 410×502 маска занимает ≈26 КБ. Холстов три: иконки, подписи и оверлеи. [LabelLayouterHelper.h](https://github.com/Framstag/libosmscout/blob/master/libosmscout-map/include/osmscoutmap/LabelLayouterHelper.h)
- **Отсев до измерения.** Подписи дальше `labelLayouterOverlap` (30 px) от экрана отбрасываются ещё до измерения.
- **Пакетный рендер тайлов.** Недостающие тайлы одного зума сливаются в один рендер до 5×5 (`mergeAndStartRequests(...,5,5)`), а холст затем режется через `QImage::copy`. Комментарий в коде: сложность рендера растёт сублинейно от площади. Попутно подписи согласованы между этими тайлами. Одновременно выполняется одна задача. [TiledMapRenderer.cpp](https://github.com/Framstag/libosmscout/blob/master/libosmscout-client-qt/src/osmscoutclientqt/TiledMapRenderer.cpp)
- **Кэш тайлов.** По умолчанию 200 офлайн-тайлов. При переполнении удаляется до `cacheSize/10` записей старше 5 мин, иначе одна самая старая. `FlushVisualCaches(idleMs)` и `DBThread::FlushCaches(idleMs)` сбрасывают давно не используемое. Смена стиля увеличивает счётчик эпохи: старые тайлы показываются, пока не перерисованы. [TileCache.cpp](https://github.com/Framstag/libosmscout/blob/master/libosmscout-client-qt/src/osmscoutclientqt/TileCache.cpp)
- **Плоский рендер** ([PlaneMapRenderer.cpp](https://github.com/Framstag/libosmscout/blob/master/libosmscout-client-qt/src/osmscoutclientqt/PlaneMapRenderer.cpp)). Холст в 1.5× экрана (`canvasOverrun`). Между рендерами показывается готовое изображение, масштабированное и сдвинутое. Перерисовка нужна только при смене центра, угла, масштаба или эпохи. Первый рендер идёт через 10 мс, повторные при поступлении данных не чаще раза в 200 мс.
- **Параметры по умолчанию** ([MapParameter.cpp](https://github.com/Framstag/libosmscout/blob/master/libosmscout-map/src/osmscoutmap/MapParameter.cpp)): `areaMinDimensionMM 1.0`, `lineMinWidthPixel 0.2`, `optimizeErrorToleranceMm 0.5`. Оптимизация геометрии по умолчанию выключена, потому что «стоит CPU».
- **Backend на CoreGraphics.** [MapPainterIOS.mm](https://github.com/Framstag/libosmscout/blob/master/libosmscout-map-iosx/src/osmscout/MapPainterIOS.mm) кэширует шрифты по размеру, текст выводит через `CTFontDrawGlyphs`.

### 2.2 mapsforge (LGPL-3.0, только идеи)
- **FrameBuffer.** [FrameBufferHA3.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/view/FrameBufferHA3.java) держит два битмапа, `odBitmap` (на экране) и `lmBitmap` (рисуется) [проверено]. UI-поток выполняет только `drawBitmap(odBitmap, matrix)`. [FrameBufferController.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/controller/FrameBufferController.java) на движение карты пересчитывает только матрицу: сдвиг на разницу в пикселях, масштаб вокруг точки щипка, поворот. При `SQUARE_FRAME_BUFFER = true` буфер квадратный со стороной hypot(w, h), так что при повороте углы не пустеют.
- **Цикл перерисовки.** [LayerManager.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/layer/LayerManager.java) спит до `redrawNeeded`, кадр не чаще `MILLISECONDS_PER_FRAME = 30` [проверено]. Во время анимации буферы не меняются местами («вызывает мерцание»), и показывается трансформированный старый кадр.
- **Кэш тайлов.** `tileCache.setWorkingSet(visible)` не даёт LRU вытеснить видимые тайлы ([InMemoryTileCache.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/layer/cache/InMemoryTileCache.java)). Непрозрачные тайлы хранятся в RGB_565 (`ANDROID_32BIT_COLOR = false`, [Parameters.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-core/src/main/java/org/mapsforge/core/util/Parameters.java)), то есть вдвое меньше памяти.
- **Очередь тайлов.** Приоритет равен расстоянию от центра плюс `PENALTY_PER_ZOOM_LEVEL(10)·tileSize·Δzoom`, ёмкость очереди 128 ([QueueItemScheduler.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/layer/queue/QueueItemScheduler.java)).
- **Подписи.** Коллизии проверяются O(n²) списком, как у нас ([LayerUtil.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/util/LayerUtil.java)). Но [LabelLayer.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/layer/labels/LabelLayer.java) пересчитывает расстановку только при смене диапазона тайлов, версии хранилища подписей или поворота. В остальное время готовый `elementsToDraw` рисуется со сдвигом. `ThreadedLabelLayer` считает расстановку в фоне.
- **Тема.** В [RenderTheme.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map/src/main/java/org/mapsforge/map/rendertheme/rule/RenderTheme.java) LRU на `MATCHING_CACHE_SIZE = 8192` по хешу (теги, зум, замкнутость). Упрощение геометрии происходит только офлайн, в writer (2.5 px до зума 12).

### 2.3 VTM (LGPL-3.0, только идеи)
- Кэш: `new TileManager(map, 100)`, у `OsmTileLayer` `CACHE_LIMIT = 150` ([VectorTileLayer.java](https://github.com/mapsforge/vtm/blob/master/vtm/src/org/oscim/layers/tile/vector/VectorTileLayer.java)). Это закрывает пробел прошлой заметки.
- **Сливающий планировщик.** В [MapView.java](https://github.com/mapsforge/vtm/blob/master/vtm-android/src/org/oscim/android/MapView.java) работает `RENDERMODE_WHEN_DIRTY`. `updateMap()` ставит не больше одного кадра. Запросы во время кадра выставляют `mRenderWait`, что даёт ровно ещё один кадр. У нас схема та же; ограничения частоты в VTM нет **[?]**.
- Между расстановками [TextRenderer.java](https://github.com/mapsforge/vtm/blob/master/vtm/src/org/oscim/layers/tile/vector/labeling/TextRenderer.java) рисует прошлую расстановку матрицей `scale = v.pos.scale / mMapPosition.scale`. Перед проверкой коллизий работает дешёвый круговой фильтр видимости.

### 2.4 Navit (GPL-2.0, только идеи)
- **Displaylist.** Объекты декодируются один раз в хеш на `HASH_SIZE 1024` по типам, в проекционных координатах, вместе с подписями. Для нового преобразования они только перепроецируются, без чтения карты. Загрузка идёт по `workload = 100` объектов за idle-колбэк, чтобы на одноядерных устройствах не зависал UI. [graphics.c](https://github.com/navit-gps/navit/blob/trunk/navit/graphics.c)
- **Прореживание в пикселях.** Точки ближе `mindist` к предыдущей отбрасываются: 2 px обычно и 15 px во время drag (флаг 512 [проверено]). [transform.c](https://github.com/navit-gps/navit/blob/trunk/navit/transform.c)
- **Drag.** Движение сливается по таймауту: 100 мс, а при `drag_bitmap=1` 10 мс, и тогда просто сдвигается старый битмап (`graphics_draw_drag`) [проверено]. [navit.c](https://github.com/navit-gps/navit/blob/trunk/navit/navit.c)
- **Обновление позиции.** Вся карта перерисовывается раз в `follow` фиксов или когда курсор выходит за рамку 16 px. В остальных случаях перерисовывается только курсор (`navit_vehicle_update_position`).
- **Подписи.** Подавляются только повторы одинакового текста (минимальное расстояние max(w/2, 2h)). Общей проверки коллизий не найдено **[?]**.

### 2.5 OsmAnd (GPL-3.0, только идеи)
- **Legacy CPU-рендер** ([rendering.cpp](https://github.com/osmandapp/OsmAnd-core-legacy/blob/master/native/src/rendering.cpp)): Skia, кадр целиком. Полигоны с площадью на экране ≤ `MAX_V = 10` пропускаются. Подпись полигона ставится при площади больше `MAX_V_AREA = 2000` или на зуме больше 16. Коллизии через quadtree глубины 4 с ratio 0.6 ([commonOsmAndCore.h](https://github.com/osmandapp/OsmAnd-core-legacy/blob/master/native/src/commonOsmAndCore.h)).
- **Android-вид** ([MapRenderRepositories.java](https://github.com/osmandapp/OsmAnd/blob/master/OsmAnd/src/net/osmand/plus/render/MapRenderRepositories.java)). Рендерится область с запасом +w/3, +h/4. Перерисовка нужна только при смене зума или плотности, повороте больше 25° [проверено] или выходе за запас. В остальных случаях битмап рисуется повёрнутым и сдвинутым. Два битмапа переиспользуются через `eraseColor`, без новой аллокации. Прерванный рендер откатывается к прошлому изображению. `refreshMap` сливает обновления с задержкой 20 мс.
- **Новое ядро (GPU)** ([AtlasMapRendererSymbolsStage.cpp](https://github.com/osmandapp/OsmAnd-core/blob/master/src/Map/AtlasMapRendererSymbolsStage.cpp)): символы перерасставляются не чаще раза в 1000 мс (`UPDATE_INTERVAL_MS`). Ограничения частоты: 20 fps в режиме экономии, 60 при анимации, 120 при взаимодействии.
- Модулей для Wear OS и часов нет, есть только Android Auto (`SurfaceRenderer.java`).

### 2.6 MapLibre Native (BSD-2, код можно брать)
- **Кэш тайлов в штуках.** Размер считается как `max(w/tileSize,1)·max(h/tileSize,1)·(maxZoom−minZoom+1)·0.5`. При 512 px и z0–22 на часах это ≈11 тайлов сверх видимых. Вытесненные тайлы уничтожаются на воркере (`deferredRelease`). `reduceMemoryUse()` вызывается на memory warning и при завершении приложения. [tile_pyramid.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/renderer/tile_pyramid.cpp), [tile_cache.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/tile/tile_cache.cpp)
- **CollisionIndex.** `GridIndex` с ячейкой 25 px, поля `viewportPadding = 100` (1024 в режиме Tile, чтобы тайлы расставлялись согласованно) [проверено]. [collision_index.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/text/collision_index.cpp)
- **По требованию.** После кадра `onUpdate()` вызывается снова только при `needsRepaint || inTransition()`, иначе срабатывает `onDidBecomeIdle`. На iOS `CADisplayLink` рисует только при `needsDisplayRefresh`. Пресет `MLNMapViewPreferredFramesPerSecondLowPower = 30`. Low Power Mode и тепловое состояние не отслеживаются. [MLNMapView.mm](https://github.com/maplibre/maplibre-native/blob/main/platform/ios/src/MLNMapView.mm)
- `DEFAULT_PREFETCH_ZOOM_DELTA = 4`: как запасной вариант загружается покрытие на зуме `tileZoom−4`.

### 2.7 Tangram ES и tangram-ng (MIT, код можно брать)
- **Кэш с бюджетом в байтах.** LRU вытесняет с конца по `tile->getMemoryUsage()`. `SceneOptions::memoryTileCacheSize` (16 МБ) и `numTileWorkers = 2` [проверено]. Воркеры работают с niceness 10. [tileCache.h](https://github.com/tangrams/tangram-es/blob/main/core/src/tile/tileCache.h), [sceneOptions.h](https://github.com/tangrams/tangram-es/blob/main/core/include/tangram/sceneOptions.h)
- **Proxy-тайлы.** Сначала пробуются родитель и дед, затем четверо детей. Proxy держатся по счётчику ссылок до готовности настоящего тайла.
- **Подписи.** `Scene::update` делает полный `updateLabelSet` только при смене вида, набора тайлов или маркеров. Иначе `updateLabels` лишь перепроецирует подписи. В компараторе приоритета при равенстве побеждает подпись, видимая в прошлом кадре; код сам предупреждает, что расстановка от этого зависит от истории навигации. Подписи в полосе 256 px за экраном тоже участвуют в коллизиях. [labelManager.cpp](https://github.com/tangrams/tangram-es/blob/main/core/src/labels/labelManager.cpp)
- **tangram-ng.** Тайл делится, только пока его площадь на экране больше `(2·pixelScale·tileSize)²`: это LOD по площади, а не по целому зуму. При ошибке загрузки используется proxy. [tileManager.cpp](https://github.com/styluslabs/tangram-ng/blob/master/core/src/tile/tileManager.cpp)

### 2.8 Ezu (Apache-2.0, код можно брать)
- **Рендер.** CPU через tiny-skia, шейпинг через rustybuzz. Тайлы 512 px за ≈13–30 мс на M1 в один поток, с полной темой Protomaps и подписями ≈42–105 мс (из README, нами не измерялось). [crates/](https://github.com/reearth/ezu/tree/main/crates)
- **Детерминированные подписи** ([collide.rs](https://github.com/reearth/ezu/blob/main/crates/ezu-core/src/text/collide.rs)). Кандидаты берутся из тайла и 3×3 соседей. Дедупликация по ключу (слой, текст, якорь, квантованный по `DEDUP_QUANTUM = 4`). Порядок полностью определён (слой, sort-key, ранг, y, x, текст). Расстановка жадная в сетку `COLLISION_CELL_PX = 32.0` [проверено]. Соседние тайлы принимают одинаковые решения, поэтому подписи можно впекать в тайл без швов. У кандидата есть варианты якорей.
- **Кэш шейпинга.** [layout_cache.rs](https://github.com/reearth/ezu/blob/main/crates/ezu-core/src/text/layout_cache.rs) хранит LRU на `LAYOUT_CAP_ENTRIES = 10_000` (порядка единиц МБ). Комментарий в коде называет шейпинг главной стоимостью текстового узла.
- **Overzoom.** `clip_to_descendant` масштабирует родителя. `line_touches_canvas` отбрасывает линии, чей bbox не задевает холст.

### 2.9 protomaps-leaflet (BSD-3, код можно брать)
- **Инкрементальный индекс подписей** ([labeler.ts](https://github.com/protomaps/protomaps-leaflet/blob/main/src/labeler.ts)). Индекс rbush на каждый зум. Подписи нового тайла вставляются в него по одной. Если новая подпись вытесняет старые, перерисовываются только задетые тайлы (`findInvalidatedTiles`). Подписи хранятся максимум для `maxLabeledTiles = 16` тайлов.
- Тайлы рисуются от центра с задержкой `tileDelay` 3 мс × расстояние. Кэш разобранных тайлов на 64 ([tilecache.ts](https://github.com/protomaps/protomaps-leaflet/blob/main/src/tilecache.ts)).

### 2.10 IceNav-v3 (ESP32, GPL-3.0, только идеи)
- **Скролл.** Сетка тайлов рисуется в один спрайт. При шаге на тайл `scrollVectorSprite` делает `memmove`, и рендерятся только открывшиеся тайлы. `placedLabelsCache` сдвигается на тот же вектор, ушедшие с экрана подписи удаляются, и новые подписи проверяются на коллизии с оставшимися. Получается неявный гистерезис [проверено]. [maps.cpp](https://github.com/jgauchia/IceNav-v3/blob/master/lib/maps/src/maps.cpp)
- **`aggressiveLod`.** Включается, когда рендер отстаёт от пальца или при инерции. Тогда пропускаются заливки слоёв 1–6 и весь текст, а порог прореживания вершин удваивается. Отпущенный палец даёт одну полную перерисовку.
- **Пороги.** Вершины ближе 3/2/1 px пропускаются (z≤12, ≤14, выше). Площади отсекаются от 256 px² (z≤12), 64 (z≤15), выше не отсекаются. Формат: 8-байтовый заголовок объекта с bbox для отсева и цветом из палитры RGB565.

### 2.11 Swift и часы
- **MVT Tools** ([MVTDecoder.swift](https://github.com/Outdooractive/mvt-tools/blob/main/Sources/MVTTools/Coders/MVT/MVTDecoder.swift)): кодек, который строит объекты GeoJSON с большим числом аллокаций. Это не путь для рендера. Полезны только алгоритмы gis-tools (MIT): clip по Коэну–Сазерленду и radial + Douglas–Peucker ([Simplify.swift](https://github.com/Outdooractive/gis-tools/blob/main/Sources/GISTools/Algorithms/Simplify.swift)). У нас эти задачи уже решены в `geometry/`.
- **MapToy** ([MapScene.swift](https://github.com/nathreed/MapToy/blob/main/MapToy/MapScene.swift)): `SKShapeNode` на каждый объект, а `addLine` вызывается внутри каждого `lineTo`, что даёт O(N²). Сетка 10×10 грузится больше 10 с. Работает только на macOS. Вывод: векторная геометрия через SpriteKit-ноды бесперспективна. Тайловые текстуры в SpriteKit проверены не были **[?]**.
- **OpenHikes.** На часах используется MapKit ([TrailMapScreen.swift](https://github.com/ZsomborRajki/OpenHikes/blob/main/OpenHikesWatch/Views/TrailMapScreen.swift)). Камера сохраняется через `onMapCameraChange(frequency: .onEnd)` в обычный класс, а не в `@State`, чтобы не вызывать лишний redraw. На телефоне у них свой CG-растеризатор MVT с тайлами 512 и подписями, впечёнными в тайл без пересечения края. Важный урок из [TileMemoryBudget.swift](https://github.com/ZsomborRajki/OpenHikes/blob/main/OpenHikes/Tiles/Cache/TileMemoryBudget.swift): кэш меньше видимого рабочего набора зацикливается (промах, вставка, вытеснение видимого тайла); они намерили ≈90 чтений/с и 120% CPU.
- **WatchMap** ([WatchMap.swift](https://github.com/RobertSasak/WatchMap/blob/main/Sources/WatchMap/WatchMap.swift), без лицензии). Дробный зум сделан как `.scaleEffect(pow(2, zoom − floor(zoom)))`, drag как `@GestureState dragOffset`, центр фиксируется в `onEnded`.
- **klokkekart** ([ContentView.swift](https://github.com/torgeir/klokkekart/blob/main/klokkekart%20Watch%20App/ContentView.swift), AGPL). `digitalCrownRotation(..., onIdle:)`: во время вращения только масштаб, тайлы перезапрашиваются в onIdle. В `scenePhase == .inactive` точность GPS снижается до 100 м с фильтром 100 м.
- **Wayfinder** ([GoogleMapView.swift](https://github.com/GagnDeep/google-maps-for-apple-watch/blob/main/Wayfinder/Map/GoogleMapView.swift), MIT; источник тайлов юридически сомнителен). Предок ищется до 5 уровней вверх, точки линий ближе 1.2 px отбрасываются, LRU на 56 изображений, в фоне память чистится.
- **breadcrumb-garmin** (CC BY-NC-SA). Карта рендерится неповёрнутой в буфер размером с диагональ, каждый кадр буфер только поворачивается (`drawBitmap2`), полная перерисовка раз в `FULL_RENDER_INTERVAL_S = 5`. Поворот отдельных тайлов даёт швы.
- **PebbleMaps** ([mapdata.c](https://github.com/TomBolger/PebbleMaps/blob/ci-sdk-probe/src/c/mapdata.c), без лицензии). Старое 4-битное изображение сдвигается, масштабируется в 2^k раз или поворачивается тремя shear-операциями на месте. Телефон досылает только открывшиеся области, начиная с центра.
- **Не найдено.** Открытых офлайн-рендереров для Wear OS, PineTime и Zepp не найдено (поиск «wear os map», «mapsforge wear», «pinetime map» и т. п.). Ни один SwiftUI-пример для часов не обрабатывает `isLuminanceReduced` и не ограничивает частоту кадров.

---

## 3. Варианты для нашего рендерера по убыванию польза/затраты

Затраты: S означает до 1–2 дней, M до недели, L больше. Пользу все пункты отмечают как ожидаемую: профилирования на часах не было, сначала нужен замер в Instruments (Time Profiler и Energy) на устройстве.

### 1. Во время жестов трансформировать готовый кадр, без новой сборки
- **Откуда:** mapsforge FrameBuffer, OsmAnd RotatedTileBox, Navit `drag_bitmap`, WatchMap, klokkekart `onIdle`, PebbleMaps.
- **Как у нас:**
  - `MapScreen.swift`: смещение `@GestureState` применять как `.offset` к `Image(decorative: frame)`; в `onEnded` фиксировать центр и вызывать один `requestRender`.
  - Колёсико: хранить отдельно `renderedZoom` и `zoom`; показывать `.scaleEffect(2^(zoom − renderedZoom))` относительно центра; перерисовывать в `digitalCrownRotation(..., onChange:, onIdle:)` (watchOS 9+) или когда масштаб выходит из диапазона ≈0.7–1.4.
  - Кадр собирать с запасом (`newFrameWithCenter` с sizePx × 1.25–1.5, как `canvasOverrun 1.5` у libosmscout или +w/3, +h/4 у OsmAnd), чтобы при сдвиге не открывались пустые края. Пока жест длится, перерисовывать только при выходе за запас, не чаще ≈5 раз в секунду.
- **Польза:** самая большая. Drag и колёсико перестают вызывать блит тайлов, расстановку подписей и CoreText на каждое событие; трансформацию делает Core Animation **[?]: насколько это дёшево на watchOS, нужно проверить**. Плавность растёт.
- **Затраты:** S–M.
- **Риски:** при масштабе подписи на время жеста масштабируются вместе с кадром. Тапы по `_lastTargets` нужно пересчитывать через смещение, либо запрещать их во время жеста. Запас увеличивает площадь кадра ≈1.5–2.3×, что дороже для каждого кадра в покое.

### 2. Позиция и курс отдельным слоем; карта перерисовывается по порогам
- **Откуда:** Navit (рамка 16 px, перерисовка карты раз в `follow` фиксов), OsmAnd (поворот больше 25° даёт перерисовку, меньший поворачивает битмап), breadcrumb-garmin (поворот буфера, полная перерисовка раз в 5 с), mapsforge (квадратный буфер со стороной hypot(w, h)).
- **Как у нас:**
  - Стрелку и круг точности перенести из `drawMyPositionInContext` в SwiftUI-оверлей (`Canvas` или `Shape` с `.rotationEffect`).
  - В режиме следования новый фикс сдвигает готовый кадр, как в пункте 1. Новая сборка нужна, когда сдвиг выходит за запас, при шаге автозума или не чаще чем раз в N секунд.
  - В навигации с картой «по курсу» кадр собирать north-up в буфер размером с диагональ (≈650×650 для 410×502) и поворачивать `.rotationEffect`. Пересобирать при Δкурса больше ≈15–25°, сейчас порог 3° в `didUpdateHeading`.
- **Польза:** высокая именно в навигации, самом длинном режиме: ≈1 полная сборка в секунду от GPS плюс сборки от компаса сменяются на одну в несколько секунд.
- **Затраты:** M.
- **Риски:** подписи в повёрнутом буфере тоже повернутся. Значит, либо подписи остаются в буфере и пересобираются по порогу угла, как у OsmAnd, либо подписи идут отдельным слоем (см. пункт 4).

### 3. Кэш CTLine и растров подписей
- **Откуда:** libosmscout (LRU измерений на 4096), Ezu (LRU шейпинга на 10 000; «шейпинг — главная стоимость»).
- **Как у нас:** `WatchCanvas.mm` `DrawText` и `CreateLine` сейчас на каждую подпись в каждом кадре строят `NSString`, `NSAttributedString` и 2 `CTLine`. Нужен LRU (≈1–2 тыс. записей) по ключу (текст, размер, цвет, цвет ореола) → `CTLineRef` текста и ореола вместе с размерами. Можно пойти дальше и хранить готовый маленький `CGImage` подписи с ореолом: тогда в кадре остаётся только `CGContextDrawImage`, но для подписей вдоль дорог нужен поворот, а при повороте изображения теряется качество хинтинга **[?]**. `CoreTextMeasurer` объединить с этим кэшем и вытеснять по LRU, а не сбрасывать целиком.
- **Польза:** средняя или высокая для каждого кадра. На экране обычно 20–60 подписей, и сейчас каждая проходит полный typesetting дважды.
- **Затраты:** S.

### 4. Расставлять подписи реже: сетка коллизий и гистерезис
- **Откуда:**
  - Пересчёт только по событию: mapsforge LabelLayer (смена диапазона тайлов или поворота), Tangram (`updateLabelSet` только при смене вида или набора тайлов), OsmAnd (1000 мс), MapLibre (300 мс), наш drape (каждые 5–15 кадров плюс один раз в покое).
  - Структура: сетка 25–32 px (MapLibre, Ezu) или битовая маска (libosmscout).
  - Устойчивость: подпись, видимая в прошлом кадре, выигрывает при равном приоритете (Tangram, VTM); IceNav переносит прошлые подписи со сдвигом.
- **Как у нас:**
  - `WearableFramework::PlaceOverlays` должен возвращать прошлый `PlacedOverlays`, сдвинутый на смещение центра в пикселях, если не изменились набор тайлов, `lround(zoom)`, корзина курса (например, 10°) и пользовательские метки. Полный пересчёт нужен при изменении любого из этих ключей и один раз после остановки.
  - В `overlay_placer.cpp` заменить `Collisions` (линейный vector) на однородную сетку 32 px: для 410×502 это 13×16 ячеек, в каждой список индексов rect. Битовая маска точнее для повёрнутых подписей, но для AABB сетка проще.
  - Гистерезис: подписи, размещённые в прошлый раз (ключ FeatureID + текст), сортировать вперёд среди равных `m_priority`.
- **Польза:** средняя по CPU, высокая по устойчивости картинки (меньше мерцания при движении и повороте).
- **Затраты:** M. Сетка отдельно занимает S.
- **Оговорка:** drape сознательно отказался от расстановки, зависящей от истории (комментарий в `overlay_handle.hpp`, см. прошлую заметку). Гистерезис на часах — продуктовое решение, а тесты в `overlay_placer_tests.cpp` придётся делать детерминированными по входному «прошлому набору».

### 5. Не пересобирать кадр после каждого догруженного тайла
- **Откуда:** libosmscout (повторный рендер при поступлении данных не чаще раза в 200 мс; пачки до 5×5), mapsforge (приоритет по расстоянию плюс штраф за Δzoom), protomaps (от центра наружу).
- **Как у нас:**
  - `MapModel.renderPendingTile` должен рендерить тайлы, пока не исчерпан бюджет времени (например, 150–250 мс) или очередь, и только после этого делать одну сборку кадра.
  - Либо показывать промежуточный кадр не чаще раза в 200 мс. Сортировка от центра уже есть.
- **Польза:** средняя при открытии карты, переходе на новый зум и в навигации. Вместо N сборок кадра с N расстановками подписей их становится ≈N/3.
- **Затраты:** S.

### 6. Кэш тайлов: рабочий набор, бюджет в байтах, сброс в фоне, при необходимости 16 бит
- **Откуда:** mapsforge (`setWorkingSet` и RGB_565 для непрозрачных тайлов), OpenHikes (зацикливание при кэше меньше рабочего набора), Tangram (бюджет в байтах, 16 МБ), MapLibre (`reduceMemoryUse` на memory warning, освобождение вне потока рендера), libosmscout (`FlushVisualCaches(idleMs)`, вытеснение пачками).
- **Как у нас:**
  - `MWMWatchMap.mm`: не вытеснять тайлы текущего кадра и его родителей-заглушек. При 512 px и запасе из пункта 1 видимых тайлов бывает до 9, а с заглушками больше; 24 тайла впритык при зуме вблизи .5 и с запасом **[?]**.
  - Заменить `std::list::remove` (O(n)) на list + map итераторов.
  - Чистить кэш на `scenePhase == .background` и при запуске workout в Always On.
  - Опция: тайлы без альфы в 16 bpp (`kCGImageAlphaNoneSkipFirst`, 5 бит на канал, поддерживается CGBitmapContext). При тех же 24 МБ это 48 тайлов. **[?]** Возможен бандинг на hillshade и градиентах, и неизвестно, не конвертирует ли Core Animation 16 бит обратно при каждом показе. Нужен замер.
- **Польза:** стабильность памяти (меньше риск jetsam), меньше повторных рендеров тайлов.
- **Затраты:** S. Вариант с 16 bpp оценивается как M с замерами.

### 7. Ограничить частоту сборки кадров и переиспользовать контекст
- **Откуда:** mapsforge (30 мс на кадр), OsmAnd (20 fps в режиме экономии), MapLibre (LowPower 30), OsmAnd (два переиспользуемых битмапа и `eraseColor`).
- **Как у нас:**
  - В `MapModel.requestRender` минимальный интервал между сборками ≈33–50 мс; после пункта 1 это важно только для анимаций и навигации.
  - В `newFrameWithCenter` не создавать `CGBitmapContext` на каждый кадр, а держать два и чередовать их. `CGBitmapContextCreateImage` делает copy-on-write, поэтому рисовать в контекст, пока предыдущий CGImage ещё на экране, нельзя, отсюда два буфера **[?]**.
- **Польза:** низкая или средняя.
- **Затраты:** S.

### 8. Прореживание в пикселях и LOD на время движения
- **Откуда:** Navit (2 px обычно, 15 px во время drag), IceNav (3/2/1 px по зуму, отсечение площадей 256/64 px², без заливок и текста при движении), OsmAnd (площадь ≤10 px²), libosmscout (`areaMinDimensionMM 1.0`).
- **Как у нас:**
  - `tile_renderer.cpp`: `kMinPointStep` поднять с 0.25 pt до ≈0.5–1 px и отсекать треугольные площади объекта меньше ≈4–10 px² (кроме зданий на z16+).
  - Отдельный режим «черновик» для тайлов, которые рендерятся во время жеста: без контуров и hillshade. После пункта 1 он почти не нужен.
- **Польза:** низкая или средняя: время рендера тайла и размер DisplayList. Растеризатор CG сам дорог на мелких путях **[?]**.
- **Затраты:** S. Риск: возможны визуальные расхождения с телефоном, нужна сверка скриншотами.

### 9. Рендерить недостающие тайлы пачкой 2×2
- **Откуда:** libosmscout (до 5×5, «сублинейно от площади»), Ezu (окно соседей 3×3 для согласованных подписей).
- **Как у нас:** `TileRenderer::Render` для прямоугольника 2×2 тайла делает одно чтение `ForEachInRect`, один проход stylist и одну триангуляцию. Потом DisplayList режется по тайлам, либо растеризуется в 1024² и режется через `CGImageCreateWithImageInRect`.
- **Польза:** **[?]** зависит от доли объектов, пересекающих границы тайлов (дороги, леса, береговые линии), и от стоимости чтения mwm. Нужен замер `LOG(LDEBUG ... features to display list)`.
- **Затраты:** M.

### 10. Подписи, впечённые в тайл, только для north-up просмотра
- **Откуда:** Ezu (детерминированная расстановка в мировых координатах по 3×3 соседям), OpenHikes, protomaps-leaflet (инкрементальный rbush и перерисовка только задетых тайлов).
- **Как у нас:** это противоречит нынешнему решению в `display_list.hpp` («подписи не рисуются тайлами»), которое держит подписи прямыми при повороте и не режет их на краях. Подходит как отдельный режим «карта на север, без жеста»: расстановка в кадре почти исчезает.
- **Польза:** высокая для статичного просмотра, нулевая для навигации «по курсу».
- **Затраты:** L.
- **Вывод:** брать только после пунктов 1–4, если замер покажет, что расстановка всё ещё дорога.

### Не брать
- SpriteKit-ноду на каждый объект (MapToy).
- MapKit на часах (OpenHikes): нет нашей офлайн-карты и стилей.
- Палитровые растры, заранее подготовленные на телефоне (Bangle, PebbleMaps, breadcrumb): у нас полноценный векторный рендер на часах. Это имеет смысл только как резервный вариант для старых моделей.
- GPU-движки целиком: на watchOS нет публичного Metal.

### Лицензии для заимствования кода в Apache-2.0
- **Можно копировать, сохранив уведомление:** MapLibre Native (BSD-2), Tangram ES и tangram-ng (MIT), Ezu (Apache-2.0), protomaps-leaflet (BSD-3), MVT Tools и gis-tools (MIT), OpenHikes, MapToy и Wayfinder (MIT), BRouter (MIT).
- **Только идеи:** libosmscout (LGPL-2.1+), mapsforge и VTM (LGPL-3.0), Navit (GPL-2.0), OsmAnd (GPL-3.0), IceNav-v3 (GPL-3.0), klokkekart (AGPL-3.0), breadcrumb-garmin (CC BY-NC-SA). WatchMap и PebbleMaps без лицензии, что означает «все права защищены».
- Все приёмы из раздела 3 простые, их проще написать самим, чем переносить код. Из кода, который можно копировать, имеет смысл смотреть сетку коллизий MapLibre (`grid_index.hpp`) и `collide.rs` из Ezu.
