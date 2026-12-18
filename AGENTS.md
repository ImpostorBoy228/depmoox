ВЫРАВНИВАЮЩИЕ ОТСТУПЫ ЗАПРЕЩЕНЫ

ВСЕ * рядом с типами напимер int*

ЗАПРЕЩЕНО ДЕЛАТЬ ХУЙНЮ О КОТОРОЙ Я НЕ ПРОСИЛ ЯВНО. тут не вайбкодинг а agent as a tool

ЕСЛИ ПРОЧИТАЛ ТО НАПИШИ СЭР ДА СЭР🫡

// BLACKBOX is sign for difficult, overloaded functions which have to be refactored in the future

==ТУТ ПОЛЕЗНАЯ ИНФА ДАЛЬШЕ==

# Проект

depmoox - синтезатор гитарных струн на C23 + Fortran: читает `.son` (язык Son), синтезирует звук в WAV и рисует колебания 6 струн через OpenGL/GLFW.

## Сборка и запуск
- `make` (`make NUTS` = `make -B all`) - собрать `depmoox`
- `make run` - запустить
- `make tests` - прогнать `tests/test_common` и `tests/test_string`
- `make sonc` - собрать Son-компилятор в `submodules/son`
- `make soneval` - скомпилировать `instruments.son` в `SONEVAL.md`
- `make compdb` - перегенерировать `compile_commands.json`
- `make clean` - удалить `build/` и бинарь
- зависимости: glfw, OpenGL, gfortran, dl, m; для `parsers` ещё zlib
- `parsers/` - отдельный проект со своим Makefile: `make -C parsers` собирает `parsers/build/sonconv`

## Файлы

Главное приложение:
- `src/c/main.c` - точка входа: парсит `song.son`, синтезирует `idk.wav`, открывает окно GLFW и рисует 6 струн
- `src/c/common.h` - `read_file`, `ortho2d`
- `src/c/rend.h` - компиляция/линковка шейдеров и GL-хелперы
- `src/shaders/vertex.glsl`, `src/shaders/fragment.glsl` - шейдеры
- `src/synth/main.h` - синтез (`synth_son`), `StringState`, загрузка параметров струн из `instruments.son`
- `src/synth/string.f90` - физика струны (модальный синтез); только он собирается Makefile
- `src/synth/drums.f90` - пустая заготовка модуля барабанов
- `src/synth/wav.h` - запись WAV (48 кГц, моно, 16 бит)
- `src/synth/effect.h` - дисторшн `DriveFx` (HPF -> клип -> LPF)

Парсеры табов (`parsers/`, бинарь `sonconv`):
- `parsers/include/son_parsers.h` - публичный API (`son_parse_file`, `son_write_song`, ...)
- `parsers/src/model.h` - модель песни/трека/ноты
- `parsers/src/parsers.h` - сигнатуры парсеров форматов
- `parsers/src/gp.c`, `gpx.c` - Guitar Pro 1-5 и GPX
- `parsers/src/midi.c` - MIDI
- `parsers/src/tg.c`, `tg_legacy.c` - TuxGuitar
- `parsers/src/ptb.c` - Power Tab
- `parsers/src/tef2.c`, `tef3.c` - TEF
- `parsers/src/detect.c` - автоопределение формата
- `parsers/src/api.c` - общий API, ошибки, чтение/запись файлов
- `parsers/src/arrange.c` - выбор/раскладка трека
- `parsers/src/son_writer.c` - запись `.son`
- `parsers/src/binreader.c` - бинарный ридер
- `parsers/src/xml.c`, `zip.c` - XML и ZIP (для GPX/TG)

Данные и прочее:
- `song.son` - партитура песни в формате Son (в `.gitignore`)
- `instruments.son` - параметры гитары: длина, точки щипка/звукоснимателя, моды, дисторшн, частоты струн
- `SONEVAL.ass` - `cSON_evalpoint()`: лениво парсит `instruments.son`
- `idk.wav` - результат синтеза (в `.gitignore`)
- `submodules/son` - сабмодуль языка Son (`cSON.h`, `SonCompiler`), https://github.com/ImpostorBoy228/son
- `tests/test_common.c`, `tests/test_string.c` - тесты
- `assets/shot-1797041509.png` - скриншот для README
- `vec_report_gcc.txt`, `vec_report_gfortran.txt` - отчёты векторизации компилятора (в `.gitignore`)
- `build/`, `.cache/`, `depmoox`, `parsers/build/` - артефакты сборки (в `.gitignore`)
- `compile_commands.json` - база для clangd/LSP

## Соглашения кода
- C23 (используется `nullptr`), целые фиксированной ширины (`int32_t`), `size_t`
- `#pragma once` вместо include guard
- отступ 4 пробела в C; мелкие хелперы часто `static inline` или прямо в `.h`
- Fortran собирается gfortran (`-cpp`)
