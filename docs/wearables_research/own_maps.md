# Свои карты: что есть в открытом коде и чего не хватает

Исследование от 28 декабря 2026 года. Владелец хочет потом перенести к себе работу с картами OpenStreetMap и хранить карты
у себя. Код читался в `wearables-integration-5` на `9d3372416` и в `origin/master` на `2f1f94cfe`. Свою карту ещё не собирали.

**Короткий вывод.** Хранить у себя готовые файлы можно хоть сейчас, при условии указания авторства. Собирать самим тоже
можно, но открытый генератор не пишет в карту **тропы и рельеф**, а на них держатся наши часы. Запись троп
придётся написать самим; упаковщик рельефа нашёлся в истории, в ранней версии формата. Чтение и рисование карт открыто целиком.

## Из чего состоит карта

| Файл | Что внутри | Размер всего мира |
|---|---|---|
| `<страна>.mwm` | дороги, места, поиск, маршруты, тропы | 81 ГБ, 1166 файлов |
| `<квадрат>.twm` | рельеф и горизонтали | 21 ГБ, 1702 файла |
| `countries.json`, `twm_grid.json` | каталог: имена, размеры, контрольные суммы | меньше 1 МБ |

Австрия 0,7 ГБ, Беларусь 0,4 ГБ, Польша 2 ГБ, все без рельефа.

## Что открыто, а чего нет

| Часть | Состояние |
|---|---|
| Чтение, рисование, поиск, маршруты | открыто: `libs/wearable` и слои под ним, без `map` и `drape` |
| Сборка `.mwm` из данных OSM | открыта: `generator/`, `tools/python/maps_generator` |
| Тропы внутри `.mwm` (секции `relations`, `rel_offs`, `rel_osmids`) | **записи нет** ни у нас, ни в `origin/master`, есть только чтение. Формат виден: `RouteRelation::Write` в `libs/indexer/route_relation.hpp`, пример записи в `relation_track_tests.cpp` |
| Сборка `.twm` | программы целиком нет, в комментариях она зовётся «terrain generator». Формат описан в `libs/terrain/terrain_serdes.hpp`. Упаковщик сетки был открыт в версиях 1 и 2, см. ниже |
| Горизонтали по-старому, прямо в `.mwm` | открыто: `tools/topography_generator`, `generator/isolines_generator.*`, высоты дорог в `generator/altitude_generator.*` |

Авторы на вопрос об открытости генератора ответили, что оставляют за собой право не публиковать сразу правки внутренних
инструментов ([обсуждение 11249](https://github.com/organicmaps/organicmaps/issues/11249)).

## Что нашлось в истории (поиск 28 декабря 2026 года)

Наша копия истории урезана (133 коммита), поэтому искали на GitHub: коммиты, ветки, запросы на слияние, поиск по коду, CoMaps.

**Тропы: записи не было никогда.** Их добавил коммит [62a09858e](https://github.com/organicmaps/organicmaps/commit/62a09858e)
(июнь 2025): чтение, формат и `RouteRelation::Write`, а в генераторе только «Relations control bit», который всегда пишется
нулём. Это и есть место, куда встанет наша запись. Второй вид формата, с порядком участков:
[915076cc9](https://github.com/organicmaps/organicmaps/commit/915076cc9). У CoMaps то же самое: чтение есть, записи нет.

**Рельеф: упаковщик был.** Черновик [13253](https://github.com/organicmaps/organicmaps/pull/13253) в коммитах `db7889f6c`
(формат 1) и `8d3ee452e` (формат 2) содержит `ChainEncoder` и `SerializeFeatureGeometry`: они пишут готовую сетку
треугольников. С формата 3 (`78eb40cd7`) из кода их убрали. Копии: [own_maps_refs](own_maps_refs/README.md).
- Наше чтение принимает только формат 3. Либо дописать упаковку под него, либо вернуть чтение формата 2.
- Самый подробный слой хранится не сеткой, а квадратами высот. Чтение принимает их и без сжатия (`RasterCodec::Raw`), а
  для сжатия SZ3 код есть у нас: `sz3_decoder_tests.cpp`, `EncodeFrame`.
- Чего нет нигде: превращения высот в сетку треугольников и общей программы. Для начала хватит простой ровной сетки.
- Всё это прочитано в коде, ничего не собирали.

**CoMaps** (форк Organic Maps): генератор открыт, есть инструкция
[«свой сервер карт»](https://github.com/comaps/comaps/blob/main/docs/DEPLOY_OWN_MAP_SERVER.md) с готовыми программами раздачи.
Их рельеф старого вида, горизонтали внутри `.mwm`; файлов `.twm` нет. Лицензию их готовых карт не нашли.

## Лицензии (наше прочтение, не заключение юриста)

- Готовые файлы Organic Maps: своя лицензия, `DATA_LICENSE.txt`. Использовать и раздавать можно, если на карте, в «О программе»
  и в главном меню стоит «Map data © OpenStreetMap and Organic Maps» со ссылками на оба сайта. Для выпуска под своей
  маркой (white-label) нужно письменное разрешение: legal@organicmaps.app. **Для своего приложения это надо выяснить заранее.**
- Данные OpenStreetMap: ODbL, нужно указание авторства. На своих картах из OSM условия Organic Maps к файлам не действуют.
- Код: Apache 2.0, `NOTICE` просит заметное упоминание Organic Maps со ссылкой.
- Высоты: Copernicus, SRTM, Sonny, ETOPO, у каждого источника своё указание авторства.

## Порядок, когда дойдёт дело

Шаги с условиями готовности: [MAPS_GENERATOR_PLAN.md](../MAPS_GENERATOR_PLAN.md).

1. **Копия готового.** Своё хранилище с той же раскладкой: `maps/<версия>/<файл>.mwm`, `terrain/<версия>/<файл>.twm`.
   Каталоги лежат внутри приложения и должны быть той же версии. Адреса серверов: `METASERVER_URL` и `DEFAULT_URLS_JSON` в
   `private.h`, часы берут их оттуда же (`MapsCatalog::GetMetaServerUrl`). На телефоне для пробы есть команда
   `?map-download-server:`. Вместе с картами хранить исходники той же версии: карты и код связаны.
2. **Проба сборки** одной маленькой страны из выгрузки OSM: время, память, сравнение с готовой картой по секциям.
3. **Запись троп** в генераторе: секции выше, сверка с готовой картой той же страны.
4. **Рельеф**: сначала брать готовые `.twm`, свой сборщик писать последним, от найденного упаковщика. Высоты меняются
   редко. Запасной путь без `.twm`: горизонтали по-старому, внутри `.mwm`, но тогда без теней склонов.
5. Время и память на сборку всего мира в открытых источниках не нашли, мерить на одной стране.

## Что это значит для работы сейчас

- Красота карты (M5) делается только в стилях и при рисовании, не в данных: она подойдёт к любым картам, готовым и своим.
- Новое для часов держать в `libs/wearable` и `libs/cpu_render`, без зависимости от `map` и `drape`: эту часть и переносить.

## Ссылки

**Organic Maps**
- Генератор карт: [maps_generator](https://github.com/organicmaps/organicmaps/blob/master/tools/python/maps_generator/README.md),
  метро: [SUBWAY_GENERATION.md](https://github.com/organicmaps/organicmaps/blob/master/docs/SUBWAY_GENERATION.md),
  тексты Википедии: [wikiparser](https://github.com/organicmaps/wikiparser), сервер адресов: [meta](https://github.com/organicmaps/meta)
- Тропы: [62a09858e](https://github.com/organicmaps/organicmaps/commit/62a09858e), [915076cc9](https://github.com/organicmaps/organicmaps/commit/915076cc9), [4321ee90d](https://github.com/organicmaps/organicmaps/commit/4321ee90d)
- Рельеф: запросы [13253](https://github.com/organicmaps/organicmaps/pull/13253) (черновик с упаковщиком), [13952](https://github.com/organicmaps/organicmaps/pull/13952), [14137](https://github.com/organicmaps/organicmaps/pull/14137) (влитые, без него)
- Об открытости генератора: [обсуждение 11249](https://github.com/organicmaps/organicmaps/issues/11249), [статья в вики OSM](https://wiki.openstreetmap.org/wiki/OrganicMaps)

**CoMaps**
- [Свой сервер карт](https://github.com/comaps/comaps/blob/main/docs/DEPLOY_OWN_MAP_SERVER.md), [настройка раздачи](https://github.com/comaps/comaps/blob/main/tools/python/maps_generator/CDN_SETUP_INSTRUCTIONS.md), [генератор](https://github.com/comaps/comaps/tree/main/tools/python/maps_generator)
- Программы раздачи: [comaps-map-distributor](https://codeberg.org/gedankenstuecke/comaps-map-distributor), [comaps-server](https://github.com/myanesp/comaps-server)

**Данные**
- Выгрузки OSM по странам: [Geofabrik](https://download.geofabrik.de/); лицензия: [ODbL](https://www.openstreetmap.org/copyright), [Produced Work](https://osmfoundation.org/wiki/Licence/Community_Guidelines/Produced_Work_-_Guideline)
- Высоты: [Copernicus DEM](https://spacedata.copernicus.eu/collections/copernicus-digital-elevation-model), [SRTM](https://www.earthdata.nasa.gov/data/instruments/srtm), [Sonny](https://sonny.4lima.de), [ETOPO 2022](https://www.ncei.noaa.gov/products/etopo-global-relief-model)
- Сжатие высот: [SZ3](https://github.com/szcompressor/SZ3); SPERR лежит в `3party/sperr`

**Вид карты (M5)**
- Свободные значки: [Maki](https://mapbox.com/maki), [Temaki](https://github.com/tyrasd/temaki), [Pinhead](https://github.com/dschep/pinhead)
