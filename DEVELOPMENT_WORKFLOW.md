# Development and Release Workflow

This is the permanent development and release policy for **Desktop Clock Native**
(`mohsensalar1991-sudo/desktop-clock-cpp`). It applies to every future task in this repository unless
the user gives a different instruction in the current conversation. Read it before changing anything
in the repository.

## Project baseline and conventions

| Item | Value |
| --- | --- |
| Repository | `mohsensalar1991-sudo/desktop-clock-cpp` |
| Production branch | `main` |
| Stable release | **1.0.0** |
| Release tag | `v1.0.0` (immutable) |
| Release commit | `325373f3121a2e70d12fba7674686fb3c3d139e2` |
| Current `main` baseline at policy setup | `46ce0f7d609bdb96b4737904a2f9e1c3bc7edaaf` (post-release cleanup, no production code change) |
| Recovery branch | `backup/v1.0.0-stable` at the setup-time `main` commit (immutable) |
| Release asset | `DesktopClockNative-1.0.0-windows-x64.zip` |
| Release asset link | https://github.com/mohsensalar1991-sudo/desktop-clock-cpp/releases/download/v1.0.0/DesktopClockNative-1.0.0-windows-x64.zip |
| Stack | C++20, CMake 3.20+, Win32, Direct2D/DirectWrite, no third-party dependencies |
| Existing CI | `.github/workflows/ci.yml` (`main` pushes and PRs), `soak.yml`, `weight-shots.yml` |
| Development CI | `.github/workflows/prerelease.yml` (`dev/**` pushes and manual dispatch) |

Architecture:

- `src/core` - portable C++20 core, no `windows.h`; builds and tests on Linux and Windows.
- `src/ui` - portable custom Settings UI framework and model; builds and tests on Linux and Windows.
- `src/render` - Direct2D / DirectWrite clock and Settings rendering (Windows).
- `src/platform` - Win32 platform services (Windows).
- `src/app` - application entry point, manifest and resources (Windows).
- `tests` - test executables; `tools` - release, measurement, screenshot and long-run tooling.

Build and test commands (same as CI):

```sh
# Linux core and UI tests (portable parts)
cmake -S . -B build -DDESKTOPCLOCK_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# Windows x64 Release build and all tests
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Test executables: `core_tests` and `ui_tests` on Linux and Windows; `render_tests`,
`widget_window_tests`, `phase4_platform_tests` and `settings_window_tests` on Windows.
`settings_window_tests` is also run directly by CI to measure Settings open time. Release
packaging uses `tools/Package-Release.ps1`, measurement uses `tools/Measure-Process.ps1` and
long-run checks use `tools/Test-LongRun.ps1`.

## 1. Backup and recovery

### Recovery points

- The original release commit `325373f3121a2e70d12fba7674686fb3c3d139e2` is preserved by the
  existing tag `v1.0.0` and by the published release asset.
- The setup-time stable `main` state `46ce0f7d609bdb96b4737904a2f9e1c3bc7edaaf` (post-release cleanup
  with no production code change) is preserved by the immutable backup branch
  `backup/v1.0.0-stable`. Both are pushed to `origin`.
- GitHub release `v1.0.0` and its asset `DesktopClockNative-1.0.0-windows-x64.zip` are a permanent
  downloadable fallback. Never edit, replace or delete them.
- Every future stable release gets its own immutable backup branch `backup/vX.Y.Z-stable` created
  from the release commit before any post-release development begins.
- Every commit pushed to a `dev/**` branch and every GitHub Pre-release is an additional recovery
  point. Development branches are never force-pushed.

### Rules

- Before starting any change, verify the current state (`git status`, `git log --decorate -1`, and
  the stable tag) and make sure a recovery point exists for the stable baseline. Never start work
  directly on `main`.
- Never overwrite, move or delete an existing stable tag, release, release asset or backup branch.
  New work always uses new branches, commits and version tags.
- Never use `git push --force` on `main`, `backup/*`, tags or shared development branches, and never
  recreate an existing tag (`git tag -f`).
- Do not discard pre-existing uncommitted workspace changes unless the user explicitly asks;
  preserve them or move them carefully.

### Rollback

- Fetch remote state and inspect recovery points:
  `git fetch origin --tags`; `git log --decorate --oneline -n 20 --all`.
- Recover the release commit or the stable baseline locally without modifying the backup branch:
  `git switch -c restore/v1.0.0 v1.0.0` for the exact released commit, or
  `git switch -c restore/baseline backup/v1.0.0-stable` for the setup-time `main` state.
  `main` and the backup branch remain untouched.
- Roll back a development change on a pushed history with `git revert <commit>` so history is kept.
  To continue from an earlier development state, create a new `dev/<topic>` branch from that commit
  instead of rewriting the existing branch.
- Recover the shipped application by downloading the previous stable release asset from the release
  link above or from the GitHub Releases page.

## 2. Isolated development

- `main` is the production/stable branch. Keep `main` and the latest stable release untouched until
  the user explicitly approves a release. Never merge unfinished changes into `main`.
- Do all new work on a separate development branch named `dev/<short-topic>` (for example
  `dev/development-workflow`), created from `main` (or from the currently approved development line
  when continuing an approved cycle). Reuse the same development branch through testing, feedback
  and corrections, and keep it pushed so remote CI and recovery remain available.
- Commit regularly with clear, descriptive messages: an imperative summary line and a body giving
  the why and impact where useful. Do not mix unrelated changes in one branch or commit series.
- Respect the existing architecture and conventions: C++20, CMake, MSVC x64 Release static CRT,
  no third-party dependencies unless the user asks, portable `src/core` and `src/ui`, Windows-only
  code in `src/platform`, `src/render` and `src/app`, and existing test and tooling locations.
- Keep changes scoped to the task. Do not reformat, rename or clean up code the task does not touch.

## 3. Testable builds and pre-releases

- After each meaningful development stage, push the `dev/**` branch (or run the workflow manually on
  that branch). `.github/workflows/prerelease.yml` builds and tests the project, packages the
  executable, uploads a fallback GitHub Actions artifact and publishes a GitHub **Pre-release**.
- The pre-release workflow runs the Linux core/UI tests and the Windows x64 Release build with all
  tests and the executable manifest verification. It is independent of `ci.yml` and never touches
  `main` or existing stable tags/releases.
- Pre-release identification:
  - Tag: `dev-<branch-slug>-<run-id>-a<attempt>` (never a `vX.Y.Z` stable tag).
  - Title: `Desktop Clock Native <base-version>-dev.<short-sha> development build (<branch>, <sha>)`.
  - Asset: `DesktopClockNative-<base-version>-dev.<short-sha>-windows-x64.zip`.
  - GitHub release flag: `--prerelease`; never mark a development build as the stable/latest release.
  - Body: branch, commit, base version from `CMakeLists.txt`, development status, changes since
    `main` (or the latest commits when `main` is unavailable), and installation notes.
- After each stage, report to the user:
  - a direct download link of the form
    `https://github.com/mohsensalar1991-sudo/desktop-clock-cpp/releases/download/<tag>/<asset>`;
  - the build version, commit and development status;
  - a brief summary of changes and the test results.
- Fallback if GitHub Pre-releases cannot be created: the workflow always uploads the archive as the
  GitHub Actions artifact `DesktopClockNative-dev-<short-sha>-windows-x64`; provide that artifact and
  the same version/status/change summary.
- Never modify or replace assets or notes of an existing stable release to publish a development
  build. Every development build gets a new tag and release.

## 4. Testing and approval

- Development is iterative: change on the development branch, commit and push, let tests and CI
  run, publish the development pre-release, then collect user testing and feedback and make
  corrections on the same development branch. Repeat as many times as needed.
- Keep all changes isolated on the development branch until the user explicitly approves the final
  result. Approval must be explicit in the conversation; a green build or a published pre-release
  is not approval.
- Never merge into `main`, create an official stable release/tag, or deploy to production without
  the user's explicit permission. Pre-releases stay marked as pre-releases until that approval.
- Report failures, limitations and unverified items honestly; do not claim a test passed unless it
  was run.

## 5. Final release

Only after the user explicitly approves the final result:

1. Confirm the approved development branch and commit, ensure the branch is up to date and pushed,
   and check there are no unrelated or uncommitted changes in the release scope.
2. Run the final tests on the exact release commit:
   - Linux core/UI configure, build and `ctest --output-on-failure`;
   - Windows x64 Release configure, build and `ctest -C Release --output-on-failure`;
   - executable manifest verification, `settings_window_tests`, and the measurement, screenshot and
     long-run checks applicable to the release;
   - confirm CI is green.
3. Update the version, documentation and changelog in the same release scope:
   - bump the project version in `CMakeLists.txt` if the release changes it;
   - add `docs/RELEASE_NOTES_<new-version>.md` (keep existing release notes files untouched);
   - update `docs/PROJECT_STATUS.md`, `README.md`, `docs/User-Guide-FA.md` and
     `docs/Manual-Checks-FA.md` where behaviour or verification status changed;
   - keep `tools/Package-Release.ps1` consistent with the new version (it currently packages
     `docs/RELEASE_NOTES_1.0.0.md` as `RELEASE_NOTES.md`);
   - update the changelog. This repository currently records release changes in the release notes
     and `docs/PROJECT_STATUS.md`; if `CHANGELOG.md` exists or is adopted, update it as well.
4. Merge the approved changes into `main` (merge commit or fast-forward, never force-push). Do not
   include unapproved changes and do not touch existing tags, releases or backup branches.
5. Re-run the final tests on the resulting `main` commit if the merge created a new commit.
6. Create the official stable tag `vX.Y.Z` on the `main` release commit and publish the official
   GitHub Release (not a pre-release, marked latest) with the archive built from that commit using
   `tools/Package-Release.ps1`. Verify the asset downloads correctly.
7. Create `backup/vX.Y.Z-stable` at the release commit and keep it immutable. Never overwrite or
   delete earlier releases, tags, assets or backups.
8. Report the release links, version, installation files and final test results to the user.

## 6. Permanent repository rules

- This file is the permanent source of truth for the development and release process.
  `AGENTS.md` references it and holds the repository's agent instructions.
- Read both `DEVELOPMENT_WORKFLOW.md` and `AGENTS.md` before starting any task.
- The user's instruction in the current conversation takes precedence over this file; if a request
  conflicts with the approval or backup rules, ask or follow the explicit user instruction and state
  the deviation.
- Respect the existing architecture, technology stack, test procedures and release conventions.
  Adapt to this project's actual structure instead of introducing unnecessary complexity or new
  dependencies.
- Policy changes follow the same development-branch and approval flow as code changes.
