# Build Native Map (Vietnamese)

## Requirements
- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++** (MSVC x64 + Windows SDK)
- CMake 3.20 or newer

## Build and test
Open PowerShell in the repository root and run:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\build_native_windows.ps1 -Configuration Release
```

For Module 7.2V the script configures the x64 Visual Studio generator, builds the Native verifier, wheel/drag, collectible, location, treasure, book, flamingo, exploration and Ahol count tests and `LeonidaNativeMap`, runs all thirteen CTest tests, then creates `LeonidaNativeMap-Vietnamese-Module7.2V-Release.zip` if successful.

**Do not install the output if compilation or CTest fails.** The output is Native Map only; Standalone Map is intentionally not built or modified by this script. The package contains `LeonidaNativeMap.asi` and the required `LeonidaMap\data` + `LeonidaMap\icons` folders. It deliberately does not package `progress.json`.

## Important verification boundary
A successful verifier/build does not prove compatibility with every game/port/ViceHook version. Test in a backed-up game profile first. Keep only one edition `.asi` installed at a time.

## Module 7.1C (wheel/drag routing candidate)
See [Vietnamese build, installation, runtime test and rollback guide](docs/MODULE_7_1C_FIX_VI.md).
If CMake is installed inside Visual Studio Build Tools on another drive,
prepend its bin directory to PATH before invoking the script. Diagnostics
are off by default. Keep all existing INI, JSON, data and icons on upgrades;
copy only the built ASI while the game is fully closed.

## Module 7.2D (read-only pilot)
See [Vietnamese pilot guide](docs/MODULE_7_2D_VI.md) for scope, build, installation, rollback and testing. No pilot setting is persisted; three verified MapGenie mappings by default; separately opt in to 464-card scanning and the Gamersky trial.

## Module 7.2E (read-only locations)
See [Vietnamese guide](docs/MODULE_7_2E_VI.md). Independent MG location mode and GS trial, using the shared card poller.

## Module 7.2F (Kenton unlock-ID trial)
See [Vietnamese guide](docs/MODULE_7_2F_VI.md). Independent MG treasure mode and GS trial; 2 positive samples and 39 offline candidates.

## Module 7.2G (aggregate book counter)
See [Vietnamese guide](docs/MODULE_7_2G_VI.md). Independent total-only book option, one category read per sweep. No book/Book Swap marker auto-hide; no change to manual progress or marker totals.

## Module 7.2H (split book counter)
See [Vietnamese guide](docs/MODULE_7_2H_VI.md). Supersedes the 7.2G aggregate display with separate 27/7 denominators and a cross-check of three native reads; no book marker auto-hide.

## Module 7.2I (flamingo pilot)
See [Vietnamese guide](docs/MODULE_7_2I_VI.md). The Windows script builds 11 Native CTest targets and stages Module7.2I only after all tests pass. Two verified item keys, two reviewed GS trial pairs, independent group count. Install only the ASI over a backed-up existing installation.

Module 7.2K: xem [hướng dẫn riêng](docs/MODULE_7_2K_VI.md). Build theo script hiện có, thư mục mặc định build-native-7.2K; kiểm thử 11/11 trước khi cài.

Module 7.2L: see [Vietnamese guide](docs/MODULE_7_2L_VI.md). Default build-native-7.2L. Two independent, trial group counters, no new marker hides. 12/12 Windows CTest required.

Module 7.2M: see [Vietnamese guide](docs/MODULE_7_2M_VI.md). Ahol group count only; default build-native-7.2M. 13/13 Windows CTest required.

Module 7.2N: see [Vietnamese guide](docs/MODULE_7_2N_VI.md). Trial card alias additions, stable marker ID, batch trace capture/review. Default build-native-7.2N; 13/13 Windows CTest required.

Module 7.2O: see [Vietnamese guide](docs/MODULE_7_2O_VI.md). Five newly reviewed MG keys and matching GS trial candidates; independent playlist count. Default build-native-7.2O; 13/13 Windows CTest required.

Module 7.2Q: see [Vietnamese guide](docs/MODULE_7_2Q_VI.md). Eight trace-backed individual trial keys, fixed dual-source pairs, 637 maximum reads. Runtime confirmation requires exact getter = 1. Default build-native-7.2Q; 13/13 Windows CTest required.

Module 7.2R: see [Vietnamese guide](docs/MODULE_7_2R_VI.md). Four guarded playlist trial keys; 642 maximum reads in 81 batches; 39 offline flamingo research candidates are not runtime mappings. Default build-native-7.2R; 13/13 Windows CTest required.

Module 7.2V: see [Vietnamese guide](docs/MODULE_7_2V_VI.md). Default build-native-7.2V. All 13 Windows CTest tests must pass before installing the ASI. 15 mapped flamingos and 35 research-only reads; no further pickup required for runtime validation.
