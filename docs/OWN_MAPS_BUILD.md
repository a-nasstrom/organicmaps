# Сборка своих карт

Пошаговая инструкция. Почему сделано так, откуда выбраны источники и что показали сверки:
[wearables_research/own_maps_data.md](wearables_research/own_maps_data.md). План работ:
[MAPS_GENERATOR_PLAN.md](MAPS_GENERATOR_PLAN.md).

Проверено на Mac (14 ядер, 48 ГБ) на Словении, Каринтии и Черногории. На Linux и на больших странах не проверяли.
Команды выполняются из корня репозитория.

## Из чего собирается карта

| Что | Откуда | Лицензия | Как часто брать |
|---|---|---|---|
| Дороги, тропы, здания, места | [Geofabrik](https://download.geofabrik.de/europe/slovenia.html), `slovenia-latest.osm.pbf` и `.md5` | ODbL | перед каждой сборкой, выходит каждый день |
| Море всей планеты | [osmdata](https://osmdata.openstreetmap.de/data/coastlines.html), [coastlines-split-4326.zip](https://osmdata.openstreetmap.de/download/coastlines-split-4326.zip), 932 МБ | ODbL | раз в полгода или год |
| Высоты, Европа | [Sonny](https://sonny.4lima.de/), `DTM Europe 1"` | CC BY 4.0, указать автора | с новой версией (сейчас v25) |
| Высоты, вне Европы | [Copernicus GLO-30](https://registry.opendata.aws/copernicus-dem/) или [GEDTM30](https://codeberg.org/openlandmap/GEDTM30) | свободная с указанием авторства; CC BY 4.0 | один раз, только квадраты нужной страны |
| Глубины моря, Европа | [EMODnet 2024](https://doi.org/10.12770/cf51df64-56f9-4a99-b1aa-36b8d7b743a1), шаг 115 м | CC BY 4.0, указать авторов; не для судовождения | один раз |
| Глубины моря, остальной мир | [ETOPO 2022](https://www.ncei.noaa.gov/products/etopo-global-relief-model), шаг 450 м, как в готовых картах | общественное достояние | один раз |
| Границы карт | `data/borders/*.poly` в репозитории | | |
| Карта мира для мелких масштабов | `data/World.mwm`, `data/WorldCoasts.mwm` в репозитории, готовые | | |

Копии береговой линии и Sonny лежат на общем диске Google. Ссылки и путь к ключу в файле `own_maps/DRIVE.md`; он только на
этом компьютере, в git его нет.

В своих картах должно быть всё, что есть в готовых (решение владельца, 2 января 2027). Автобусы, трамваи и троллейбусы
сборщик берёт из той же выгрузки OSM, отдельных файлов не нужно. Описаний мест и популярности
пока нет: короткие тексты появятся вместе с популярностью по QRank, до этого шаги `Descriptions` и `Popularity`
пропускаются. Ссылки на статьи Википедии в картах есть.

Нет ещё трёх полей, которые Organic Maps получает не из открытых данных: номеров и оценок отелей у их партнёра
(`external_uri`, `ratings`) и ключей их службы расписаний у остановок (`schedule_id`).

## Папка `own_maps/`

В git не попадает. 29 декабря 2026 всё, кроме `DRIVE.md`, удалено, чтобы не занимать место: карта Словении собрана и
проверена, итоги в [own_maps_data.md](wearables_research/own_maps_data.md). Чтобы собрать снова, идти по шагам с раздела
«Один раз». Места нужно около 15 ГБ: море 2,4, промежуточные файлы Словении 9, программы 1, остальное исходники и готовые
карты для сравнения.

| Папка | Что там | Можно ли удалить |
|---|---|---|
| `DRIVE.md` | ссылки на диск | нет |
| `sources/osm` | выгрузки OSM | да, скачиваются заново |
| `sources/heights/sonny_raw` | архивы Sonny как скачаны | да, есть на диске Google |
| `sources/heights/glo30_raw`, `etopo_raw` и другие `_raw` | то же, скачано скриптом | да, скачает снова |
| `sources/heights/land`, `depths`, `sources.json` | высоты и глубины для генератора | да, `fetch_heights.py` сделает заново |
| `ready/maps/<версия>`, `ready/terrain/<версия>` | готовые карты Organic Maps, образец для сравнения | да, `mirror_maps.py fetch` |
| `build/coasts` | море всей планеты, одно на все страны | да, но сборка занимает 2,5 минуты |
| `build/maps/<дата>/<версия>` | свои карты | нет |
| `build/maps/<дата>/` остальное | промежуточные файлы, около 7 ГБ на Словению вместе с копией моря | да, после проверки |
| `build/terrain/<версия>` | свой рельеф | нет |
| `checks` | черновики разовых проверок | да |

## Один раз

Сначала подготовить репозиторий по [INSTALL.md](INSTALL.md): подмодули и программы для сборки.

```bash
cmake --preset release -B build-own-maps
```

```bash
cmake --build build-own-maps --target generator_tool mwm_diff_tool terrain_generator_tool coastline_generator_tool routes_builder_tool search_quality_tool
```

```bash
python3 -m venv own_maps/.venv
```

```bash
own_maps/.venv/bin/pip install -r tools/python/own_maps/requirements.txt
```

Настройки: скопировать и поправить в копии `OMIM_PATH` и `BUILD_PATH`.

```bash
mkdir -p own_maps/build own_maps/sources/osm own_maps/sources/heights/sonny_raw && cp tools/python/own_maps/map_generator.ini own_maps/build/
```

## 1. Море

Нужно один раз на все страны. Архив читается прямо с диска Google, на компьютер не сохраняется; вместо ссылки можно дать
путь к файлу, тогда ключ не нужен. Занимает 2,5 минуты и до 14 ГБ памяти.

```bash
own_maps/.venv/bin/python tools/python/own_maps/build_coasts.py --tool build-own-maps/coastline_generator_tool --output own_maps/build/coasts --key <ключ> <ссылка>
```

## 2. Высоты и глубины

Одна команда на все карты сборки. Откуда брать каждый квадрат, скрипт знает сам из таблицы
`tools/python/own_maps/sources.toml`: в Европе это Sonny, где его нет Copernicus, в США будет USGS 3DEP (ещё не
проверено), под водой EMODnet, а за его краем ETOPO. Где море, он узнаёт по береговой линии из шага 1, поэтому
квадраты открытого моря делаются сами.

```bash
own_maps/.venv/bin/python tools/python/own_maps/fetch_heights.py --maps Slovenia_East Slovenia_West Austria_Carinthia Montenegro
```

Получаются две папки и файл в `own_maps/sources/heights`:

- `land`: высоты суши, для дорог (`SRTM_PATH` в настройках) и для рельефа;
- `depths`: глубины, только для рельефа. В `land` их класть нельзя: по ней генератор ставит дороги, и мосты с паромами
  окажутся под водой;
- `sources.json`: из чего и когда сделан каждый квадрат, его контрольная сумма и подписи всех взятых источников. Эти
  подписи надо показать в приложении.

Copernicus и глубины скачиваются сами, ключ не нужен. Архивы Sonny Google отдаёт только вошедшему в аккаунт: положить
`N46E014.zip` и другие в `sonny_raw` руками или указать свою папку на общем диске: `--drive <ключ> <диск> <папка>`, с
настоящим диском это ещё не проверено. Если источник обязан иметь квадрат, а его нет, или для части суши нет высот,
скрипт останавливается и пишет, чего не хватает. С `--offline` ничего не скачивает.

У EMODnet скачивается только прямоугольник вокруг квадрата, около 6 МБ. Сетки глубин грубее берега, и у самой воды в них
местами стоит суша; такие клетки берутся от ближайших глубин и сходят к нулю у берега.

Квадраты Sonny перечислены в таблице (`squares`), для новой страны их надо дописать. Порядок строк там и есть порядок
выбора: дыры первого источника закрываются следующим. Если для квадрата лучше другой источник, его вписывают в
`except` с причиной.

Квадрат Котора N42E018 берётся у Sonny: с ним с готовой картой до 3% совпали 15 веломаршрутов Черногории из 18 и все
17 пеших, а с Copernicus 10 и 12. На крутой тропе над Котором из-за других высот велосипед уходит в объезд на 14 км.

## 3. Карты

Скачать свежую выгрузку и её `.md5`, 300 МБ. Для другой страны поправить имя файла в `PLANET_URL` в `map_generator.ini`.

```bash
(cd own_maps/sources/osm && curl -fLO https://download.geofabrik.de/europe/slovenia-latest.osm.pbf && curl -fLO https://download.geofabrik.de/europe/slovenia-latest.osm.pbf.md5)
```

Дальше сама сборка:

```bash
(cd tools/python && ../../own_maps/.venv/bin/python -m maps_generator --config ../../own_maps/build/map_generator.ini --countries="Slovenia_*" --skip="IsolinesInfo,Descriptions,Popularity,MwmDiffs")
```

### Несколько стран за одну сборку

Соседние карты собирают вместе, из выгрузок одного дня. Выгрузки переводят в `.o5m` и сливают в один файл. Программа
`osmconvert` появляется в `own_maps/build/osmctools` после первой сборки.

```bash
(cd own_maps/sources/osm && for c in slovenia montenegro austria; do ../../build/osmctools/osmconvert $c-latest.osm.pbf --drop-author --drop-version --out-o5m -o=$c.o5m; done)
```

```bash
(cd own_maps/sources/osm && ../../build/osmctools/osmconvert slovenia.o5m montenegro.o5m austria.o5m --out-o5m -o=countries.o5m && echo "$(md5 -q countries.o5m)  countries.o5m" > countries.o5m.md5)
```

В `PLANET_URL` указать `countries.o5m`, в `--countries` перечислить карты:
`"Slovenia_*, Austria_Carinthia, Montenegro"`. Три страны собираются около 15 минут.

Выгрузка больше самой карты нужна в двух случаях:

- карта это часть страны: для Каринтии нужна выгрузка всей Австрии, отдельной у Geofabrik нет;
- граница карты проходит не точно по границе выгрузки, и у самой границы может не хватить дорог. Это мелочь: в Словении,
  собранной без Италии, Хорватии и Венгрии, таких нашлось несколько штук.

Словения занимает около 8 минут. Результат в `own_maps/build/maps/<дата>/<версия>/`. В журнале будет сообщение, что берег
собрать не удалось и он загружается: так и должно быть, из выгрузки одной страны берег не собрать, берётся готовый из шага 1.

Своя карта работает вместе с готовой картой мира `data/WorldCoasts.mwm`. Та прячет своё море там, где загружена карта страны,
поэтому сборщик кладёт в карту страны всё спрятанное море (`--ready_world_coasts`). Если заменить `WorldCoasts.mwm` другим,
карты надо пересобрать, иначе часть моря станет сушей.

## 4. Рельеф

Тени склонов и горизонтали. Блок задаётся юго-западным углом и размером в градусах, для Словении их два, 5 секунд.
Глубина подставляется только там, где по береговой линии море; без `--depths` оно плоское:

```bash
own_maps/.venv/bin/python tools/python/own_maps/build_terrain.py --tool build-own-maps/terrain_generator_tool --heights own_maps/sources/heights/land --depths own_maps/sources/heights/depths --output own_maps/build/terrain --maps Slovenia_West Slovenia_East --blocks N45E013:3x2 N46E016:1x1
```

## 5. Сверка с готовой картой

Один раз скачать готовые карты для сравнения. Для маршрутов через границу нужны и соседи:

```bash
own_maps/.venv/bin/python tools/python/own_maps/mirror_maps.py fetch Slovenia Austria_Carinthia Croatia_Central "Italy_Friuli-Venezia Giulia_Trieste"
```

```bash
own_maps/.venv/bin/python tools/python/own_maps/compare_maps.py --tools build-own-maps --ready own_maps/ready/maps/261110 --own own_maps/build/maps/<дата>/<версия>
```

Папка `261110` называется по версии `data/countries.json`, после обновления каталога номер будет другим. Сверка идёт
меньше минуты. Сравнивает размеры карт и их секций, число объектов каждого типа, 53 маршрута (машина, велосипед,
пешком, в том числе через границу и через площадь) и 28 поисковых запросов, печатает только отличия. Дороги сверяет по
одной, на том же месте: номера и остальные поля; маркированные тропы по их номерам в OSM. Первый ответ поиска у
похожих мест иногда меняется от запуска к запуску.

Маршруты и запросы лежат в `tools/python/own_maps/compare/<страна>`, сейчас это `slovenia`, `carinthia` и
`montenegro`; для новой страны нужна своя такая папка. Нужные страны перечислить в конце команды:

```bash
own_maps/.venv/bin/python tools/python/own_maps/compare_maps.py --tools build-own-maps --ready own_maps/ready/maps/261110 --own own_maps/build/maps/<дата>/<версия> --cases slovenia carinthia montenegro
```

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

## 7. Проба на телефоне в эмуляторе

Приложение телефона молча пропускает карты новее своего каталога (`data/countries.json`). Поэтому для пробы папку надо
назвать номером не больше версии каталога, но не таким, как у готовых карт рядом, например `261109`:

```bash
adb push own_maps/build/maps/<дата>/<версия>/Slovenia_West.mwm /sdcard/Android/data/app.organicmaps.debug/files/261109/
```

Рельеф так же, в `files/terrain/261103/`. После пробы папки удалить. Для своего приложения вместо этого нужен свой каталог.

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
| Привязка адресов к улицам, поиск | `generator/search_index_builder.cpp` |
| Общественный транспорт | `generator/transit_routes.*`, `libs/transit/transit_graph_data.*` |
| Море | `tools/coastline_generator`, `generator/coastlines_generator.cpp`, `SeaAffiliation` в `generator/affiliation.*` |
| Переходы между картами, скорость сборки | `generator/routing_index_generator.*` |
| Какие метки OSM становятся какими объектами | `data/mapcss-mapping.csv`, `data/replaced_tags.txt` |
