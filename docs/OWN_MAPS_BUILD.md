# Сборка своих карт

Пошаговая инструкция. Почему сделано так, откуда выбраны источники и что показали сверки:
[wearables_research/own_maps_data.md](wearables_research/own_maps_data.md). План работ:
[MAPS_GENERATOR_PLAN.md](MAPS_GENERATOR_PLAN.md).

Проверено на Mac (14 ядер, 48 ГБ) на Словении. На Linux и на больших странах не проверяли. Команды выполняются из корня
репозитория.

## Из чего собирается карта

| Что | Откуда | Лицензия | Как часто брать |
|---|---|---|---|
| Дороги, тропы, здания, места | [Geofabrik](https://download.geofabrik.de/europe/slovenia.html), `slovenia-latest.osm.pbf` и `.md5` | ODbL | перед каждой сборкой, выходит каждый день |
| Море всей планеты | [osmdata](https://osmdata.openstreetmap.de/data/coastlines.html), [coastlines-split-4326.zip](https://osmdata.openstreetmap.de/download/coastlines-split-4326.zip), 932 МБ | ODbL | раз в полгода или год |
| Высоты, Европа | [Sonny](https://sonny.4lima.de/), `DTM Europe 1"` | CC BY 4.0, указать автора | с новой версией (сейчас v25) |
| Высоты, вне Европы | [Copernicus GLO-30](https://registry.opendata.aws/copernicus-dem/) или [GEDTM30](https://codeberg.org/openlandmap/GEDTM30) | свободная с указанием авторства; CC BY 4.0 | один раз, только квадраты нужной страны |
| Границы карт | `data/borders/*.poly` в репозитории | | |
| Карта мира для мелких масштабов | `data/World.mwm`, `data/WorldCoasts.mwm` в репозитории, готовые | | |

Копии береговой линии и Sonny лежат на общем диске Google. Ссылки и путь к ключу в файле `own_maps/DRIVE.md`; он только на
этом компьютере, в git его нет.

Описаний мест, популярности и общественного транспорта в своих картах нет, это решение владельца.

## Папка `own_maps/`

В git не попадает.

| Папка | Что там | Можно ли удалить |
|---|---|---|
| `DRIVE.md` | ссылки на диск | нет |
| `sources/osm` | выгрузки OSM | да, скачиваются заново |
| `sources/heights/sonny_raw` | архивы Sonny как скачаны | да, есть на диске Google |
| `sources/heights/sonny` | они же в виде, который читает генератор | да, `fetch_heights.py` сделает заново |
| `ready/maps/<версия>`, `ready/terrain/<версия>` | готовые карты Organic Maps, образец для сравнения | да, `mirror_maps.py fetch` |
| `build/coasts` | море всей планеты, одно на все страны | да, но сборка занимает 2,5 минуты |
| `build/maps/<дата>/<версия>` | свои карты | нет |
| `build/maps/<дата>/` остальное | промежуточные файлы, около 7 ГБ на Словению вместе с копией моря | да, после проверки |
| `build/terrain/<версия>` | свой рельеф | нет |
| `checks` | черновики разовых проверок | да |

## Один раз

```bash
cmake --preset release -B build-own-maps
```

```bash
cmake --build build-own-maps --target generator_tool terrain_generator_tool coastline_generator_tool routes_builder_tool search_quality_tool
```

```bash
python3 -m venv own_maps/.venv
```

```bash
own_maps/.venv/bin/pip install -r tools/python/own_maps/requirements.txt
```

Настройки: скопировать `tools/python/own_maps/map_generator.ini` в `own_maps/build/map_generator.ini` и поправить в нём
`OMIM_PATH` и `BUILD_PATH`.

## 1. Высоты

Европа: архивы `N46E014.zip` и другие положить в `own_maps/sources/heights/sonny_raw` и перепаковать. Какие квадраты нужны,
видно по границам страны; для Словении это N45E013–N45E015 и N46E013–N46E016.

```bash
own_maps/.venv/bin/python tools/python/own_maps/fetch_heights.py --source sonny
```

Вне Европы скрипт сам скачает квадраты нужных карт, ключ не нужен. Папку `glo30` потом указать в `SRTM_PATH`:

```bash
own_maps/.venv/bin/python tools/python/own_maps/fetch_heights.py --source glo30 --maps Slovenia_East Slovenia_West
```

## 2. Море

Нужно один раз на все страны. Архив читается прямо с диска Google, на компьютер не сохраняется; вместо ссылки можно дать
путь к файлу, тогда ключ не нужен. Занимает 2,5 минуты и до 14 ГБ памяти.

```bash
own_maps/.venv/bin/python tools/python/own_maps/build_coasts.py --tool build-own-maps/coastline_generator_tool --output own_maps/build/coasts --key <ключ> <ссылка>
```

## 3. Карты

Положить свежую выгрузку и её `.md5` в `own_maps/sources/osm`, имя файла указано в `PLANET_URL`. Дальше:

```bash
cd tools/python && ../../own_maps/.venv/bin/python -m maps_generator --config ../../own_maps/build/map_generator.ini --countries="Slovenia_*" --skip="IsolinesInfo,Descriptions,Popularity,MwmDiffs"
```

Словения занимает около 14 минут, из них 8 идёт привязка адресов к улицам в один поток. Результат в `own_maps/build/maps/<дата>/<версия>/`. В журнале будет сообщение, что берег
собрать не удалось и он загружается: так и должно быть, из выгрузки одной страны берег не собрать, берётся готовый из шага 2.

## 4. Рельеф

Тени склонов и горизонтали. Блок задаётся юго-западным углом и размером в градусах, для Словении их два, 5 секунд:

```bash
own_maps/.venv/bin/python tools/python/own_maps/build_terrain.py --tool build-own-maps/terrain_generator_tool --heights own_maps/sources/heights/sonny --output own_maps/build/terrain --maps Slovenia_West Slovenia_East --blocks N45E013:3x2 N46E016:1x1
```

## 5. Сверка с готовой картой

```bash
own_maps/.venv/bin/python tools/python/own_maps/compare_maps.py --tools build-own-maps --ready own_maps/ready/maps/261110 --own own_maps/build/maps/<дата>/<версия>
```

Меньше минуты. Сравнивает размеры, число объектов каждого типа, 52 маршрута (машина, велосипед, пешком, в том числе через
границу) и 28 поисковых запросов, печатает только отличия. Маршруты и запросы лежат в
`tools/python/own_maps/compare/slovenia`; для новой страны нужна своя такая папка. Готовые карты для сравнения:

```bash
own_maps/.venv/bin/python tools/python/own_maps/mirror_maps.py fetch Slovenia
```

Для маршрутов через границу в папку готовых карт нужны и соседи: `Austria_Carinthia`, `Croatia_Central`,
`Italy_Friuli-Venezia Giulia_Trieste`.

## 6. Проба на часах в симуляторе

Приложение часов уже должно быть установлено. Карты:

```bash
iphone/Watch/scripts/copy_maps_to_simulator.sh <симулятор> own_maps/build/maps/<дата>/<версия>/Slovenia_*.mwm
```

```bash
android/wear/scripts/copy_maps_to_watch.sh <эмулятор> own_maps/build/maps/<дата>/<версия>/Slovenia_*.mwm
```

Рельеф кладётся рядом, в `terrain/<версия>/`: на Apple Watch это папка `Documents` приложения, на Wear OS `files`. Готовые
блоки `N45E012` и `N45E015` на это время убрать, они накрывают ту же землю.

## Что важно помнить

- **У каждой сборки свой номер версии.** Приложение не сверяет дороги на границе у карт с одним номером и при разных данных
  может упасть при построении маршрута. Готовые и свои карты нельзя класть под один номер, и две сборки за один день из
  разных выгрузок тоже.
- Соседние страны лучше собирать вместе из одной выгрузки.
- Настольная программа и `routes_builder_tool` берут `World.mwm` из папки ресурсов; скрипт сверки его убирает, иначе маршруты
  между картами не строятся.

## Где что улучшать

| Что | Где код |
|---|---|
| Какие маршруты и тропы попадают в карту | `generator/route_relations.cpp` |
| Высоты дорог | `generator/srtm_parser.*`, `generator/altitude_generator.*` |
| Точность и размер рельефа | `tools/terrain_generator` |
| Лишняя горизонталь «0» в море | `tools/terrain_generator` |
| Привязка адресов в несколько потоков | `StageIndex` в `tools/python/maps_generator/generator/stages_declaration.py` |
| Море | `tools/coastline_generator`, `generator/coastlines_generator.cpp` |
| Переходы между картами, скорость сборки | `generator/routing_index_generator.*` |
| Какие метки OSM становятся какими объектами | `data/mapcss-mapping.csv`, `data/replaced_tags.txt` |
