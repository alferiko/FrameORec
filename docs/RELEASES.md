# Выпуски FrameORec · FrameORec releases

[Русский README](../README.md) · [English README](../README.en.md) · [GitHub Releases](https://github.com/alferiko/FrameORec/releases/latest)

## 0.3.5

Первый публичный выпуск. Новые установки из GitHub Releases проверяют обновления в `alferiko/FrameORec`. Существующие установки сохраняют выбранный источник. Для обновления с локальной версии используйте команды из [README](../README.md).

First public release. New installations from GitHub Releases check `alferiko/FrameORec` for updates. Existing installations keep their selected source. To switch from a local version, follow the [README](../README.en.md).

## 0.3.4

На вкладке «Общие» подсвечивается только элемент под лучом. Вкладка «Видео» и строка «Качество» теперь подсвечиваются независимо. Нажатие на любой из этих элементов по-прежнему открывает настройки видео.

On the General page, only the control under the pointer is highlighted. The Video tab and the Quality row now highlight independently. Both still open video settings.

## 0.3.3

Индикатору REC вернули исходную ширину 115 мм. Центр опущен ещё на 10% по вертикали и находится на 28,4° выше направления взгляда. Изображение доступно обоим глазам.

The REC indicator returns to its original 115 mm width. Its vertical offset is 10% lower, placing the center 28.4° above the forward view. Both eyes see the indicator.

## 0.3.2

Обе панели используют отдельные постоянные текстуры на одном устройстве Vulkan. При потере трекинга до 120 мс панель остаётся на руке. Увеличенный индикатор REC теперь расположен на 31° выше центра и виден обоим глазам.

The dashboard and wrist now use separate persistent textures on a shared Vulkan device. The wrist tolerates tracking gaps of up to 120 ms. Both eyes see a larger REC indicator 31° above center.

## 0.3.1

После фоновой проверки обновлений в процессе оверлея больше не остаётся завершившийся дочерний процесс. Проверка по-прежнему выполняется без ожидания загрузки при запуске SteamVR.

The launcher now detaches its update check before starting the overlay. A completed check no longer leaves a zombie process in the SteamVR session. Downloads still run in the background.

## 0.3.0

Первый отдельный выпуск FrameORec. Включает панель SteamVR, управление с запястья, калибровку предплечья, запись всего зеркала и интерфейс RU/EN/DE. Исправлены пустые файлы после быстрой отмены и слишком короткие интервалы последних кадров Iris. В этом выпуске добавлены установка без root, подписанный канал обновлений и откат.

First standalone FrameORec release. Includes the SteamVR dashboard, wrist controls, forearm calibration, full-mirror recording and RU/EN/DE UI. Fixes empty files after early cancellation and compressed final frame intervals on Iris. Adds per-user installation, signed updates and rollback.

## Пакеты · Packages

| Файл в `releases/v0.3.5` · Release file | Применение · Use |
| --- | --- |
| `FrameORec-Install-from-Windows.zip` | Распакуйте и запустите `Install.cmd` на ПК · Extract and run `Install.cmd` on the PC |
| `FrameORec-SteamFrame-arm64.pyz` | Steam Frame, Linux ARM64 |
| `FrameORec-Linux-x64.pyz` | Linux x86-64 |
| `FrameORec-Linux-i686.pyz` | Linux x86 32-bit |
| `latest.json`, `latest.sig` | Метаданные выпуска и подпись Ed25519 · Release metadata and Ed25519 signature |
| `SHA256SUMS` | Контрольные суммы · File checksums |

## Исходники и установщики · Source and installers

Ветка `main` содержит исходники. Тег `v0.3.5` указывает на их точную версию. Ветка `releases` хранит установщики, по папке на выпуск, и указатель на последнюю версию. Если папка `releases` уже есть рядом с README, повторно подключать её не нужно. Чтобы скачать обе ветки, выполните команды ниже. Для обычной установки достаточно [скачать пакет](https://github.com/alferiko/FrameORec/releases/latest).

The `main` branch holds source code. Tag `v0.3.5` identifies the source used for this release. The separate `releases` branch contains installers, versioned directories and the current index. Skip this step if `releases` is already checked out next to the README. Use the commands below to get both branches. To install the app, just [download a package](https://github.com/alferiko/FrameORec/releases/latest).

```sh
git clone https://github.com/alferiko/FrameORec.git FrameORec
cd FrameORec
git worktree add -b releases releases origin/releases
```

Для локального обновления укажите путь к корню `releases`, доступный со шлема. Файлы `latest.json` и `latest.sig` должны лежать рядом с папками версий. Через SSH с Windows ставьте обновление запуском нового `Install.cmd`. Одиночный установщик не открывает сетевой доступ к компьютеру.

For local updates, point the headset to a mounted `releases` directory. Keep `latest.json` and `latest.sig` next to the version folders. For a Windows SSH installation, rerun the new `Install.cmd` to upgrade. A standalone installer does not expose a server on the PC.

```sh
app="$HOME/.local/share/FrameORec/frameorec"
"$app" --source /path/to/releases
"$app" --update
```

Для проверки первого пакета на Linux перед запуском выполните эти команды из корня исходников. Сверяйте открытый ключ с доверенной копией. Проверка подписанного индекса подтверждает указанные в нём пакеты PYZ. В Windows контрольная сумма ARM64 встроена в установщик.

To check the first package on Linux, run these commands from the source checkout. Use a trusted copy of the public key. The signed index covers the PYZ packages. The Windows installation script carries the ARM64 package checksum.

```sh
openssl pkeyutl -verify -pubin -inkey packaging/release.pub -rawin \
  -in releases/v0.3.5/latest.json -sigfile releases/v0.3.5/latest.sig
(cd releases/v0.3.5 && sha256sum -c SHA256SUMS)
python3 - <<'PY'
import hashlib, json
from pathlib import Path
folder = Path("releases/v0.3.5")
for item in json.loads((folder / "latest.json").read_bytes())["packages"].values():
    data = (folder / item["name"]).read_bytes()
    if hashlib.sha256(data).hexdigest() != item["sha256"]:
        raise SystemExit("Checksum mismatch")
    print(item["name"], "OK")
PY
```

## Сборка · Building

На Linux x86-64 используйте компиляторы `g++`, `aarch64-linux-gnu-g++` и `i686-linux-gnu-g++`. Для кросс-тестов требуются QEMU и библиотеки нужной архитектуры. При необходимости измените пути к sysroot. Если SDK доступен локально, передайте `-DOPENVR_ROOT=/path/to/openvr` каждой команде конфигурации.

On Linux x86-64, use `g++`, `aarch64-linux-gnu-g++` and `i686-linux-gnu-g++`. Cross-tests require QEMU and the target libraries. Adapt the sysroot paths to your toolchains. To reuse a local SDK, add `-DOPENVR_ROOT=/path/to/openvr` to each configure command.

```sh
set -e
cmake -S . -B build/x64 -DCMAKE_BUILD_TYPE=Release
cmake -S . -B build/arm64 -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/linux-aarch64.cmake \
  '-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-aarch64;-L;/usr/aarch64-linux-gnu'
cmake -S . -B build/i686 -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/linux-i686.cmake \
  '-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-i386;-L;/usr/i686-linux-gnu'
for arch in arm64 x64 i686
do
  cmake --build "build/$arch" --parallel
  ctest --test-dir "build/$arch" --output-on-failure
  cmake --install "build/$arch" --prefix "$PWD/build/stage/$arch"
done
```

В репозиторий включены готовые ресурсы. Для их пересборки нужны Pillow, Inter Medium и Inter SemiBold. После изменения исходных надписей запустите `python3 tools/bake_rec.py` и `python3 tools/bake_panel.py`. Предпросмотр без гарнитуры доступен через `build/x64/frameorec --preview build/previews`.

The repository includes the prebuilt UI assets. Regeneration requires Pillow, Inter Medium and Inter SemiBold. After editing the baked labels, run `python3 tools/bake_rec.py` and `python3 tools/bake_panel.py`. Render previews without a headset with `build/x64/frameorec --preview build/previews`.

## Подписание · Signing

Перед следующей сборкой увеличьте значение `VERSION`. После тестов запустите упаковщик из корня проекта. Он проверит подпись по `packaging/release.pub`, сохранит новый каталог версии и заменит индекс последним. Существующий выпуск перезаписать нельзя. Закрытый ключ хранится за пределами репозитория. Сохраните его резервную копию в защищённом месте. Для независимого канала создайте свою пару Ed25519 и замените открытый ключ перед первой сборкой.

Increment `VERSION` before the next build. After testing, run the packager from the source root. It verifies the signature against `packaging/release.pub`, adds the version directory and replaces the current index last. Existing releases cannot be overwritten. Back up the private signing key separately, outside Git. For an independent channel, generate your own Ed25519 key pair and replace the public key before the first build.

```sh
python3 packaging/release.py --key "$HOME/.config/FrameORec/release-ed25519.pem"
```

Для одного пакета можно добавить `--arch arm64 --output build/arm-only`. Чтобы сохранить обе ветки, зафиксируйте исходники в `main` и файлы выпуска в рабочем дереве `releases`. Поставьте тег `vX.Y.Z` на коммит исходников. Никакая команда упаковщика не публикует файлы.

To create one package, add `--arch arm64 --output build/arm-only`. Commit source changes on `main` and release files in the `releases` worktree. Tag the source commit `vX.Y.Z`. The packager performs no publication.

## GitHub Releases

Для официального канала при упаковке добавьте `--repository alferiko/FrameORec`. Для своего выпуска укажите свой `OWNER/REPO`. В выпуск с тегом `vX.Y.Z` загрузите содержимое соответствующего каталога версии отдельными файлами с исходными именами. На существующей установке выберите `frameorec --source OWNER/REPO` только после публикации. Для локального режима укажите путь или `off`. Записи и настройки не отправляются.

For the official channel, pass `--repository alferiko/FrameORec` at packaging time. Use your own `OWNER/REPO` for a fork. Attach each file from the version directory to the corresponding `vX.Y.Z` release without renaming it. After publication, existing installations can opt in using `frameorec --source OWNER/REPO`. For local use, select a directory or `off`. Recordings and preferences are never uploaded.
