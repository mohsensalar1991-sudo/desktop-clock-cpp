# Agent Instructions - Desktop Clock Native

This repository contains **Desktop Clock Native**, a native C++20 / Win32 desktop clock for
Windows 10 and 11 built with CMake, Direct2D and DirectWrite, with no third-party dependencies.

Before making any change, read [DEVELOPMENT_WORKFLOW.md](DEVELOPMENT_WORKFLOW.md). It is the
permanent, mandatory development and release policy for this repository.

## Non-negotiable workflow rules

- Production branch `main` and the current stable release **1.0.0** (tag `v1.0.0` at release commit
  `325373f3121a2e70d12fba7674686fb3c3d139e2`; setup-time `main` baseline
  `46ce0f7d609bdb96b4737904a2f9e1c3bc7edaaf`) stay untouched during development. Never merge into
  `main`, create an official stable release/tag, or deploy without the user's explicit approval.
- Do all work on a separate development branch named `dev/<short-topic>`. Commit regularly with
  clear, descriptive messages. Keep main and the latest stable release isolated until approval.
- Before modifying anything, use or preserve the existing recovery points: tag `v1.0.0` (release
  commit `325373f`), branch `backup/v1.0.0-stable` (setup-time `main` baseline `46ce0f7`), and the
  release asset
  `DesktopClockNative-1.0.0-windows-x64.zip` (https://github.com/mohsensalar1991-sudo/desktop-clock-cpp/releases/download/v1.0.0/DesktopClockNative-1.0.0-windows-x64.zip).
  Never overwrite, move or delete existing stable releases, release assets, tags or backup branches;
  never force-push shared branches or tags.
- After each meaningful development stage, push the development branch; `.github/workflows/prerelease.yml`
  builds and publishes a GitHub Pre-release (or provides the workflow artifact as fallback). Give the
  user a direct download link, version and development status, and a brief summary of changes.
- Keep testing, feedback and corrections isolated on the development branch until the user explicitly
  approves the final result. Only then run final tests, update version/docs/changelog, merge into
  `main`, create the official stable release and its downloadable assets, and create the new immutable
  backup branch for that release.

## Project conventions

- Stack: C++20, CMake 3.20+, MSVC x64 Release with static CRT, Win32, Direct2D and DirectWrite; no
  third-party dependencies.
- Architecture: `src/core` and `src/ui` are portable and must build/test on Linux and Windows;
  `src/render`, `src/platform` and `src/app` are Windows-only. Keep new code in the existing layer and
  follow the project's naming, formatting and test conventions.
- Linux core/UI build and tests:

  ```sh
  cmake -S . -B build -DDESKTOPCLOCK_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
  cmake --build build --parallel
  ctest --test-dir build --output-on-failure
  ```

- Windows x64 Release build and tests:

  ```sh
  cmake -S . -B build -A x64
  cmake --build build --config Release --parallel
  ctest --test-dir build -C Release --output-on-failure
  ```

- Test executables: `core_tests`, `ui_tests`, `render_tests`, `widget_window_tests`,
  `phase4_platform_tests`, `settings_window_tests`.
- Respect existing release conventions and tooling: `tools/Package-Release.ps1`,
  `tools/Measure-Process.ps1`, `tools/Test-LongRun.ps1`, `.github/workflows/ci.yml`,
  `docs/RELEASE_NOTES_<version>.md`, `docs/PROJECT_STATUS.md`, `docs/User-Guide-FA.md` and
  `docs/Manual-Checks-FA.md`.
- Keep changes scoped to the task, do not reformat or clean up untouched code, and do not discard
  pre-existing uncommitted workspace changes unless the user asks.
