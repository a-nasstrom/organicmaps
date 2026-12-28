# Найденный упаковщик рельефа

Файлы из черновика [organicmaps/organicmaps#13253](https://github.com/organicmaps/organicmaps/pull/13253), сохранены без
изменений 28 декабря 2026 года. Лицензия Apache 2.0, авторы Organic Maps. Расширение `.txt`, чтобы их не трогали сборка и
проверка стиля. Что это и зачем: [own_maps.md](../own_maps.md).

| Файл | Откуда | Что внутри |
|---|---|---|
| `db7889f6c-terrain_serdes.hpp.txt` | коммит `db7889f6c`, `libs/indexer/terrain/` | формат 1: чтение и запись |
| `8d3ee452e-terrain_serdes.hpp.txt` | коммит `8d3ee452e`, там же | формат 2: `FeatureData`, `ChainEncoder`, `SerializeFeatureGeometry` |
| `8d3ee452e-terrain_reader.*`, `8d3ee452e-tile_mesh.*` | там же | чтение формата 2, для сверки |
