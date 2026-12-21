param(
    [ValidateSet("Release", "Debug")]
    [string]$Configuration = "Release",
    [string]$BuildDir = "build-native-7.2V"
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

Write-Host "[1/5] Checking CMake and Visual Studio C++ toolchain..."
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) { throw "CMake not found. Install CMake and Visual Studio 2022 C++ build tools." }
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "Visual Studio Installer/vswhere not found. Install Visual Studio 2022 with Desktop development with C++." }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "MSVC x64 C++ tools not found. Install the Visual Studio C++ workload and Windows SDK." }

Write-Host "[2/5] Configuring x64 build..."
cmake -S . -B $BuildDir -G "Visual Studio 17 2022" -A x64
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)." }

Write-Host "[3/5] Building Native verifiers, wheel/drag, collectible, location, Kenton, split book count, flamingo, exploration and Ahol count tests and Native Map ASI..."
cmake --build $BuildDir --config $Configuration --target leonida_native_verify leonida_wheel_diag_policy_test leonida_wheel_forward_policy_test leonida_wheel_diag_win32_test leonida_mouse_drag_policy_test leonida_mouse_drag_win32_test leonida_collectible_pilot_test leonida_location_sync_test leonida_treasure_sync_test leonida_book_count_test leonida_flamingo_sync_test leonida_exploration_counts_test leonida_ahol_count_test LeonidaNativeMap --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE). See compiler output above." }

Write-Host "[4/5] Running Native Map verification tests..."
ctest --test-dir $BuildDir -C $Configuration --output-on-failure --no-tests=error
if ($LASTEXITCODE -ne 0) { throw "Native verifier failed ($LASTEXITCODE). Do not install this build." }

Write-Host "[5/5] Staging installable Native Map package..."
$Package = Join-Path $Root "package-native-7.2V"
if (Test-Path $Package) { Remove-Item $Package -Recurse -Force }
New-Item -ItemType Directory -Force -Path (Join-Path $Package "mods\LeonidaMap\data") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $Package "mods\LeonidaMap\icons") | Out-Null
$Asi = Join-Path $Root "$BuildDir\$Configuration\LeonidaNativeMap.asi"
if (-not (Test-Path $Asi)) { throw "Built ASI not found: $Asi" }
Copy-Item $Asi (Join-Path $Package "mods\LeonidaNativeMap.asi")
Copy-Item (Join-Path $Root "assets\data\*.json") (Join-Path $Package "mods\LeonidaMap\data")
Copy-Item (Join-Path $Root "assets\icons\*") (Join-Path $Package "mods\LeonidaMap\icons")
@'
Leonida Interactive Map - Module 7.2V Native Map dual-source collectible trial

This is a limited, read-only collectible pilot, not a final release.
Settings > Game sync 7.2V (pilot) is OFF at startup; opt in per session.
All supported groups (trial) explicitly enables every available trial group in
one action. Unmapped and count-only records still require manual marking.
15 card aliases use reviewed catalog descriptions and variants; two Taufua variants are trial only, MG Junior vs GS/catalog Tusi needs live verification.
Marker details show a stable source ID for batch trace research.
Default sync applies only the three verified MapGenie markers. Expand 479 cards
(trial) is a separate opt-in; 477 eligible, Georgie/Aimie diagnostic only.
Gamersky 474 pairs (trial) is another opt-in after 479 expansion.
472 eligible; GS derives the existing scan, no additional native reads.
Locations: click MG location sync to cycle OFF -> 1 verified -> 94 trial -> OFF.
The verified seed is Badger R&D Tower. Other MG locations are offline candidates.
Gamersky 89 sites (trial) separately opts in after enabling 94-location trial.
GS location and card toggles are independent. All GS locations are trial.
Kenton: MG treasure sync cycles OFF -> 2 reported-positive samples -> 41 trial -> OFF.
Golden Glove / Ceremonial Plate use the unlock ID, not the progress entry award hash.
Gamersky 41 treasures (trial) is a separate opt-in after 41-treasure mode.
Four generic Gold Doubloon treasure markers have no confirmed key and stay manual.
Kenton pickup vs hand-in and persistence are not yet verified; zero is not proof of absence.
Shared budget: max 8 reads/200ms; 681 calls including 15 mapped flamingos, 35 diagnostic flamingo candidates and 8 exploration items.
Books / Swaps (counts) is a separate opt-in: 0-27 and 0-7, cross-checked
against the combined native count. Invalid/missing/mismatched results show
?/27 and ?/7 until a valid sweep. No book or swap marker is auto-hidden.
Book group counts are not added to map marker totals.
Flamingos is a separate opt-in with reviewed MG keys and GS pairs (trial),
and an independent group count. Only compiled, validated identities can auto-hide.
Unmapped locations stay manual. 125 is the map dataset
count, not a verified maximum in the game. Group counts do not hide markers.
Toggling flamingos preserves other completed masks; no extra GS reads.
Water / Style / Sniper / Vault displays four raw group counts, no game denominator.
Trolley Car Reefs, Sniper 1-4, and Vault Radio 1-3 have individual trial keys.
New inferred playlist IDs require an exact live getter = 1 and matching group sum.
Four probe-backed flamingo keys require live binary reads and group >= mapped positives.
35 flamingo pattern candidates are read-only diagnostics; never auto-hide.
Use scripts/module72v/capture_status.ps1 for read-only validation; no more pickups required.
Other exploration markers stay manual. Group counts never hide any marker.
Toggling exploration clears only its own state and keeps other masks.
Ahol (group count, trial) adds one independent raw category read; no marker hide.

Changing scan mode restarts the full sweep; allow gameplay time.
Toggling only the book counter preserves previously completed item masks during rescan.
Merged totals count markers, badge separately counts cards, locations and treasures per source.
Let gameplay run during initial scan; map pause may suspend the script.
Zero or invalid reads never remove manual progress.
The pilot does not save config, progress or game data. Build gate: 1794606036.
For an existing Native Map installation, CLOSE THE GAME and back up the current
mods/LeonidaNativeMap.asi outside mods. Copy ONLY the newly built ASI over the old
one. Do not replace the existing LeonidaMap data, INI, progress, or other mods.
Keep ViceHook.dll installed and only one Leonida Map edition installed.
The packaged data/icons are unchanged Module 6 assets for clean installations.
Diagnostics are OFF at startup. Language and normal controls are available.
An amber diagnostic badge appears while diagnostics are on and the overlay is visible.
Ctrl+Shift+F7: start/stop an optional read-only diagnostic session.
Ctrl+Shift+F8: hide/restore the entire overlay HWND.
Ctrl+Shift+F9: toggle marker visibility temporarily (no INI save).
F8/F9 apply only during diagnostics; stopping restores normal controls.
Diagnostic trace (wheel): mods/LeonidaMap/wheel-diagnostics-7.1C-*.log.
Close/restart the game to install/rollback (do NOT hot-unload the diagnostic ASI).
Windows build + all thirteen registered Native CTest tests passed on the machine that
produced this package. GTA VI runtime compatibility is NOT verified by CTest.
'@ | Set-Content -Encoding UTF8 (Join-Path $Package "README-INSTALL.txt")
$Zip = Join-Path $Root "LeonidaNativeMap-Vietnamese-Module7.2V-$Configuration.zip"
if (Test-Path $Zip) { Remove-Item $Zip -Force }
Compress-Archive -Path (Join-Path $Package "*") -DestinationPath $Zip -CompressionLevel Optimal
Write-Host "SUCCESS: $Zip"
