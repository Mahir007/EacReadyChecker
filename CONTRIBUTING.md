# Contributing to EACheck

## Layout

| Path | What it is |
| --- | --- |
| `src/core` | Host access, the check runner and reports, in the `eacheck_core` library, which doesn't link Qt Widgets. |
| `src/checks` | One class per requirement. A check declares the files it needs and evaluates a snapshot of them. |
| `src/parsers` | EFI signature lists, the TCG2 event log and the kernel command line. |
| `src/data` | `well-known-keys.json`, compiled in as a Qt resource. |
| `src/app` | The Qt Widgets window (`eacheck_app`). |
| `src/cli` | `--json` and `--text` output. |
| `src/decoration` | The GNOME title bar plugin's entry point. It subclasses QAdwaitaDecorations' decoration to add a shadow to unfocused windows. |
| `tests` | Qt Test binaries, the release notes script's tests, and the [fixtures](#tests). |
| `tools` | `capture-fixture.sh`, `shim-vendor-certs.py`, `compare-qt-releases.py` and `take-screenshots.sh`. |
| `packaging` | Flatpak manifest, AppImage build scripts, desktop file, metainfo and icon. |
| `docs` | Where each well-known key came from, screenshots, and the README's download buttons. |
| `third_party` | QAdwaitaDecorations, which draws the window's title bar on GNOME with a border and shadow that Qt's own lacks. |

## Requirements

- CMake 3.22 or later, Ninja, and a C++20 compiler such as GCC 11 or later.
- Qt 6.5 or later with its Wayland and SVG plugins.
- For the title bar on GNOME: Qt's private headers and Qt SVG's development files. Without them
  the window gets Qt's own title bar, which has no shadow.
- Breeze icons, for `tst_mainwindow`. The app falls back to its bundled status icons.
- `pkexec`, for "Run Full Check" and `--elevate`.

## Linux setup

apt (Debian 13 or later, Ubuntu 26.04 or later):

```sh
sudo apt install g++ git cmake ninja-build qt6-base-dev qt6-wayland qt6-svg-plugins breeze-icon-theme appstream desktop-file-utils \
  qt6-base-private-dev qt6-wayland-private-dev qt6-svg-dev
```

dnf (Fedora 43 or later):

```sh
sudo dnf install gcc-c++ git cmake ninja-build qt6-qtbase-devel qt6-qtsvg breeze-icon-theme appstream desktop-file-utils \
  qt6-qtbase-private-devel qt6-qtsvg-devel
```

pacman (Arch):

```sh
sudo pacman -S --needed gcc git cmake ninja qt6-base qt6-svg breeze-icons appstream desktop-file-utils
```

### Homebrew

Use Homebrew if your distribution ships a Qt older than 6.5. Homebrew's Qt needs glibc 2.38, so
this also installs Homebrew's glibc and GCC.

```sh
brew install glibc gcc cmake ninja qtbase qtsvg
```

Homebrew has no Breeze icons, so `ctest` needs the distribution's `breeze-icon-theme`.

Configure with this command instead of the one in the next section. `brew list --versions gcc` shows
the version for `g++-16`.

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix)" -DCMAKE_CXX_COMPILER=g++-16
```

## Building and running

```sh
git clone https://github.com/Mahir007/EacReadyChecker.git
cd EacReadyChecker
cmake -S . -B build -G Ninja
cmake --build build
./build/bin/eac-ready-checker
```

The default build type, `Debug`, has no optimisation and full debug info, and links with mold or
lld if it finds one. `-DCMAKE_BUILD_TYPE=Release` optimises with link-time optimisation and strips
the binaries. `-DBUILD_TESTING=OFF` leaves out the tests, and `-DEACHECK_VERSION=1.2.3` sets the
version, which is `0.0.0-dev` otherwise.

Builds are for x86-64-v2 CPUs, because the app should also run on a PC that's too old for Easy
Anti-Cheat and say what it lacks. To build for your own CPU, set `-march` in `CXXFLAGS`. A build with
a version stops with an error if it isn't for x86-64-v2.

CMake says whether it builds the GNOME title bar plugin. `-DEACHECK_DECORATIONS=ON` makes missing
dependencies an error, and `OFF` leaves the plugin out. The app uses the plugin only on the Qt
release it was built with and on patch releases known to match it (see
[Adding a Qt release](#adding-a-qt-release)). After any other Qt update it says so when it starts,
and a rebuild turns the plugin back on.

## Flatpak

Needs `flatpak`, `flatpak-builder` and `git` (Debian/Ubuntu also need `elfutils`). From a checkout:

```sh
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak-builder --user --install-deps-from=flathub --install --force-clean \
  build-flatpak packaging/flatpak/io.github.Mahir007.EacReadyChecker.yml
flatpak run io.github.Mahir007.EacReadyChecker
```

`--install-deps-from=flathub` installs the KDE runtime and SDK (about 1 GB) on the first build.

The sandbox can't see `/sys/firmware`, `/sys/kernel/security` or `/sys/kernel/iommu_groups`, so
reads go through `flatpak-spawn --host`. Test host access changes in the Flatpak as well as
natively.

## AppImage

The AppImage is built in an AlmaLinux 9 container with Qt from qt.io, so it runs on glibc 2.34 or
later. The build needs podman or docker, and `aqtinstall` from pip:

```sh
aqt install-qt linux desktop 6.11.3 linux_gcc_64 --archives qtbase qtwayland qtsvg icu --outputdir ~/qt
packaging/appimage/build-in-container.sh ~/qt/6.11.3/gcc_64 dist
./dist/eac-ready-checker-0.0.0-dev-x86_64.AppImage
```

The same commit gives the same file. A release version such as `1.2.0` also gets a `.zsync` file and
update information that points at the latest GitHub release. Pre-releases and dev builds don't,
because the latest release can be older than them.

| Variable | Effect |
| --- | --- |
| `VERSION` | The version it reports, `0.0.0-dev` by default. |
| `BUILD_TYPE` | `Release` by default. `Debug` is the fast build type and keeps the debug info. |
| `SOURCE_DATE_EPOCH` | The files' time, the commit's by default. |
| `CACHE_DIR` | Where the AppImage tools are downloaded, `~/.cache/eacheck-appimage` by default. |
| `PACKAGE_CACHE`, `CCACHE_DIR` | Folders for dnf's downloads and for ccache. Without them, neither is kept. |

`build-in-container.sh` runs `build-appimage.sh` in the container. To run that one without a
container, install CMake, Ninja, a C++20 compiler, curl, objdump, patchelf and file. It builds in
`build-appimage`, or in `BUILD_DIR`, and the app then needs at least the glibc and libstdc++ of the
system it was built on.

## Tests

```sh
ctest --test-dir build --output-on-failure
ctest --test-dir build -R tst_fixtures           # one binary
./build/bin/tst_checks combineStatus             # one function
./build/bin/tst_fixtures statuses:fedora-ready   # one data row
./build/bin/tst_checks -functions                # list functions; -datatags lists rows
```

Run `tst_mainwindow` and `tst_iconwidget` through `ctest`, which sets the offscreen platform they
need. The `appstream` and `desktop-file` tests only exist if CMake found `appstreamcli` and
`desktop-file-validate`, and `release-notes` if it found Python 3.9 or later and git.

`tst_fixtures` runs every check against every directory in `tests/fixtures`, without and with admin
access, and compares the statuses to `checks` and `checksElevated` in its `expected.json`. Each
directory holds the host files the checks read, under their real paths, and its `expected.json` says
what the machine is. Those marked `"synthetic": true` were written by hand. Changes to the checks
are tested on real machines. To add a machine, capture it with `tools/capture-fixture.sh` (see
[Debugging](#debugging)) and write its `expected.json` from statuses you've checked by hand.

| Variable | Effect |
| --- | --- |
| `EACHECK_SCREENSHOT_DIR` | `tst_mainwindow` saves screenshots of the window there. |
| `EACHECK_UUTILS_BIN` | A directory of plain-named uutils links for `tst_hostaccess`. It finds Homebrew's `uutils-coreutils` without this, and skips that test if there's neither. |

## Debugging

`--sysroot` reads host files below a directory instead of `/`, so the CLI or the window can run
against a fixture. Admin reads skip `pkexec` there, so `--elevate` doesn't ask for a password.

```sh
./build/bin/eac-ready-checker --sysroot tests/fixtures/fedora-ready --elevate --text
./build/bin/eac-ready-checker --sysroot tests/fixtures/no-tpm
```

`--json` shows what a check saw: `raw` under each check has the values it read, and `host` has the
transport (`direct` or `flatpak-spawn`) and how the admin read went.

To turn a machine's state into a fixture:

```sh
tools/capture-fixture.sh ~/eacheck-capture --with-event-log
```

The event log needs `sudo`. `proc/cmdline` in the capture shows the root device, so look it over
before sharing.

Without a Wayland session the window doesn't open, unless `QT_QPA_PLATFORM` sets another platform
(`xcb`, or `offscreen` for no display). `QT_DEBUG_PLUGINS=1` shows why a plugin didn't load. On
GNOME, `QT_WAYLAND_DECORATION=adwaita` gives Qt's own title bar instead of the bundled one.

## Adding a check

1. Add the class to `src/checks/Checks.h`, its `.cpp` to `src/CMakeLists.txt`, and an entry to
   `createAllChecks()`. `requests()` lists the paths it reads and `privilegedRequests()` the ones
   that need root. `evaluate()` only looks at the snapshot.
2. Add its paths to `tools/capture-fixture.sh`.
3. Add its status to `checks` and `checksElevated` in every `tests/fixtures/*/expected.json`.
4. Update the check counts in `tst_checkrunner`, `tst_cli` and `tst_mainwindow`.
5. Add a row for it to the table under "What it checks" in the README.

## Adding a well-known key

`src/data/well-known-keys.json` lists keys by SHA-256 fingerprint. Each one needs two independent
sources, recorded in [docs/well-known-keys.md](docs/well-known-keys.md).
`tools/shim-vendor-certs.py SHIMX64.EFI` prints the fingerprint and subject of every certificate a
shim trusts. It needs `objcopy` and `openssl`. A CA that isn't built into a shim comes from the
distro's package, and `sbverify --cert` checks that the distro's signed boot loader chains to it.

## Adding a Qt release

The GNOME title bar plugin uses Qt's private API. The app uses a build of it on the Qt release it
was built with and on the patch releases in `samePrivateApi` (`src/app/WindowDecoration.cpp`). When
Qt publishes a patch release, compare it with the others of its minor version:

```sh
tools/compare-qt-releases.py ~/qt-compare 6.12.1 6.12.2
```

It downloads each release from qt.io, builds the plugin against it and compares what the plugin
uses of the private API. Releases it reports as the same go in one entry, and a release that
differs starts a new one. The "not checked" rows in `tst_windowdecoration` use the first release
after an entry, so change them to the release after the new one. The script needs `aqtinstall` and
`pyelftools` from pip, and the build tools above.

## Updating the screenshots

The metainfo uses the screenshots in `docs/screenshots`, and the README those in
`docs/screenshots/readme`. To take them again after a UI change:

```sh
tools/take-screenshots.sh build
```

The script runs the window on fixtures in a headless KWin Wayland session. The metainfo's are taken
with Plasma's default settings, as Flathub asks, and the README's with the Darkly style and window
decoration and the Breeze Chameleon icons. The metainfo links to the images at a commit, so after
committing new ones, update that commit in its screenshot URLs.

The script needs:

- KWin 6.6 or later, and read and write access to a DRM render node, which it draws on with Mesa's
  software OpenGL. Without a GPU, the vgem kernel module provides one.
- Breeze, Plasma's Qt integration and Noto fonts.
- [Darkly](https://github.com/Bali10050/Darkly), with its `Darkly.colors` in
  `/usr/share/color-schemes`.
- The `Breeze Chameleon Light` and `Breeze Chameleon Dark` folders of
  [Breeze Chameleon](https://github.com/L4ki/Breeze-Chameleon-Icons) in `/usr/share/icons`.
- plasma-wayland-protocols, `wayland-scanner`, `dbus-run-session`, a C and a C++ compiler, and Qt's
  D-Bus development files.
- optipng, optionally, to make the images smaller.

## CI and releases

`ci.yml` runs on every push. The test jobs build with `Debug`, and compiler warnings are errors
there, except in the vendored title bar plugin. A build is version `0.0.0-dev+<commit>`, or the
tag's version when `release.yml` calls `ci.yml`, with `+<commit>` added for a pre-release. Dev,
alpha and beta builds use `Debug` and keep their debug info. Release candidates and releases use
`Release`.

| Job | What it does |
| --- | --- |
| `lint` | actionlint, shellcheck, ruff and clang-format. |
| `test (Debian)` | The tests on the latest Debian, with the apt packages above. |
| `test (Homebrew)` | The tests on Ubuntu with Homebrew's Qt and compiler, installed with the brew command above. |
| `test (minimum)` | The tests with the oldest versions the build accepts: Qt 6.5.0 from qt.io and CMake 3.22, on AlmaLinux 9 with GCC 11 and glibc 2.34. |
| `build-flatpak`, `check-flatpak` | Builds the Flatpak bundle in Flathub's KDE container, installs it on Ubuntu 24.04 and checks its version. |
| `build-appimage`, `check-appimage` | Builds the AppImage on AlmaLinux 9, runs it on Ubuntu 24.04 and opens its window in Weston with GNOME's settings. |

To release, push an annotated tag: `v1.2.0`, or `v1.2.0-alpha.1`, `-beta.1` or `-rc.1` for a
pre-release.

```sh
git tag -a v1.2.0 -m v1.2.0 -m "A summary of the release."
```

The message after its first line goes at the top of the release notes and becomes the release's
description in the metainfo, so write it as paragraphs and `- ` lists, with `` `code` `` for
commands. `packaging/metainfo-releases.py` builds the metainfo's `<releases>` from the tags
reachable from the commit, and a build without tags, such as a shallow clone, lists only its own
version. A pre-release is listed as `1.2.0~rc.1`, because AppStream sorts `1.2.0-rc.1` after
`1.2.0`. `release.yml` builds both packages through `ci.yml` with the tag's version and publishes
them with notes from `.github/scripts/release-notes.py`, which groups the commits by their
Conventional Commits type.

## Upkeep

| What | Where | When |
| --- | --- | --- |
| Qt patch releases | `samePrivateApi`, see [Adding a Qt release](#adding-a-qt-release). | When Qt publishes one. aqtinstall can install a release before qt.io's download pages list it. |
| The KDE runtime | `runtime-version` in the Flatpak manifest, and the `kde-6.x` container image and cache keys of the `build-flatpak` job. | When Flathub publishes a new branch and Flathub's `flatpak-github-actions` has an image for it. |
| The AppImage's Qt | `QT_VERSION` in the `build-appimage` job, and the [AppImage](#appimage) commands. | With the KDE runtime. The AppImage bundles the Qt the Flatpak runs. |
| QAdwaitaDecorations | `third_party/qadwaitadecorations`, at the commit named in `third_party/CMakeLists.txt`. | When upstream changes. Copy it unchanged, since our own changes go in `src/decoration`. Then run `compare-qt-releases.py` again on every release in `samePrivateApi`, since the private API it uses can change. |
| Pinned tools | actionlint, shellcheck, ruff, clang-format and aqtinstall in `ci.yml`, the AppImage runtime and appimagetool in `build-appimage.sh`, and the actions' major versions. | Before a release. |
| Epic's requirements | The checks in `src/checks`, the README's table of checks, and the date in `requirementsAsOf()` (`src/core/Report.cpp`). | When Epic changes the article or the setup steps, or publishes its key list. |
| Well-known keys | See [Adding a well-known key](#adding-a-well-known-key). | When a vendor adds a certificate, Epic names another distribution, or a report shows an unrecognised key from one of Epic's vendors. |
| Screenshots | See [Updating the screenshots](#updating-the-screenshots). | After a UI change. |

## Conventions

Commits follow [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/), with the area
as the scope (`app`, `checks`, `parsers`, `keys`, `host`, `report`, `tools` or `packaging`).

The build turns on Qt's strict string and keyword macros, so use `u"text"_s`, `Q_SLOTS` and
`Q_EMIT`.

Format C++ with the version of clang-format that `ci.yml` pins.

```sh
git ls-files -z '*.cpp' '*.h' | xargs -0 pipx run --spec clang-format==23.1.5 clang-format -i
```

`third_party` isn't formatted. To leave the formatting commit out of `git blame`, run
`git config blame.ignoreRevsFile .git-blame-ignore-revs` once.
