# Phostide development runbook

How to rebuild ExplorerTAP themes and verify them on a live Win11 taskbar.
Product architecture: [docs/architecture.md](architecture.md).

## Product vs developer inject

**Normal product start (what users get):** launch `out\Release\Phostide.exe`.
Host `InjectExplorerTap` finds `Shell_TrayWnd`, loads `ExplorerTAP.dll` via `WH_CALLWNDPROC`, waits for `Local\Phostide.TAP.Ready`.
**It does not kill or restart Explorer.**

**GPU theme iteration (preferred):** use `out\Release\ThemeLab.exe`. It compiles `src\ExplorerTAP\Themes.hlsl` directly (F5 or auto-reload on save). **Do not restart Explorer** just because ThemeLab was killed/relaunched — ThemeLab never loads into Explorer.

**Live taskbar / TAP DLL iteration:** Explorer must often be restarted so the old DLL unloads and XAML Diagnostics (`ixde`) can rebind cleanly. That restart is a **dev ritual only**, not product behavior — and only needed when verifying the in-Explorer paint path, not ThemeLab.

## Theme indices (`ThemeId`)

| Index | Theme | Notes |
|------:|-------|-------|
| 0 | Rainbow | Fixed ROYGBIV across thickness + atmospheric life (no hue marquee) |
| 1 | Sea Waves | Gerstner full-bar (deep teal / cyan foam toward marketing preview) |
| 2 | Weather | Storm loop (slanted rain + lightning) |
| 3 | Space | Forward cinematic nebula → stars (no rewind / no start fade-in) |
| 4 | Aurora | Green→teal→violet curtains, standing undulation |

Settings file: `%APPDATA%\Phostide\settings.json` (`theme` / `intensity` fallbacks, app-global `renderMode`, OLED Care fields including `pauseWhenLocked` / `pauseWhenFullscreen`, `monitorSettings`, `disabledMonitors`, `enabled`, …). ThemeCommand **v7** sends per-monitor paint slots (theme, intensity, enabled, `careActive`, `pauseActive`), shared `renderMode`, and OLED Care opacities/`careFlags`. Idle is **hybrid**: session AFK (`GetLastInputInfo`) dims all; while active, cursor / focused-window attendance can idle a secondary alone. Fullscreen pause (default on) sets per-slot `pauseActive` for covered monitors (`FullscreenDetect.cpp`: a visible, uncloaked app window spanning the monitor above that monitor's taskbar in z-order — focus does not matter); session lock still uses global `paused`. Settings › Monitors shows live status (`painting` / `fullscreen` / `locked` / `off` / `paused`). SoftSuspend keeps fill refs across host Enable/stop; watch-mutex must `ReleaseMutex` or the next `Phostide.exe` exits on `ERROR_ALREADY_EXISTS`. XAML whitelist: [oled-care-xaml.md](oled-care-xaml.md). Settings screenshots: crop the Settings client (~720×752 PNG) into `site/public/images/settings/` and mirror under `assets/readme/settings/` (see `site/DESIGN.md`).

Multi-monitor verify: after reinject, `%TEMP%\Phostide\tap.log` should show two `Bound fill … hash=… hwnd=…` lines with **different** hashes, then `slot[0]` / `slot[1]` with matching hashes and distinct theme/intensity when Settings differ per display.

Paint entry points live in `src/ExplorerTAP/PixelThemes.cpp` (`PaintRainbow`, `PaintSeaWavesGerstner`, `PaintWeather`, `PaintSpace`, `PaintAurora`). Dispatch: `PaintThemePixels`.

## Build

From the repo root:

```powershell
$msbuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" `
  -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" |
  Select-Object -First 1
& $msbuild "src\Phostide.sln" /p:Configuration=Release /p:Platform=x64 /m:1 /v:minimal
```

Outputs: `out\Release\ExplorerTAP.dll`, `out\Release\Phostide.exe`, `out\Release\ThemeLab.exe`, `out\Release\PhostideTests.exe`.

Unit tests: run `out\Release\PhostideTests.exe` (exit code 0 = all pass). CI (`.github/workflows/ci.yml`) runs the same build + tests and the site lint/build.

## First-run Welcome

With no `settings.json`, the host saves the defaults (Aurora 35%, OLED Care idle 5 min) and, once inject finishes, opens Settings on a Welcome page (no tab row): "Which displays are OLED?" reusing the Monitors rows. **Done** applies and closes; **Customize** applies and continues on the Taskbar tab. To test it without losing your own settings, start the host with `PHOSTIDE_SETTINGS_DIR` pointing at an empty folder.

## In-app Update now

The check reads `releases/latest`; with Settings › System › **Include pre-releases** (`updateIncludePrereleases`) it reads `releases?per_page=30` and takes the newest non-draft tag (`SelectNewestRelease`), so a newer stable still wins over an older pre-release. Toggling the option and applying re-checks at once.

Automatic checks (`autoCheckUpdates`, default on): no check at startup. `ID_UPDATE_TIMER` first fires after `kAutoUpdateFirstDelayMs` (2 min), retries every minute while the inject worker is still running, then ticks hourly; each tick queries GitHub only if `IsUpdateCheckDue` (24 h). A found tag is announced once (`notifiedUpdateTag`); a notification Windows suppresses (fullscreen, Do Not Disturb) is retried on the next tick. The tray menu's **Install update vX** calls `StartUpdateInstall` directly.

Background pre-download (`PrefetchPendingUpdate`): before the announcement, a found version's Setup is downloaded and verified (same `DownloadAndVerifySetup` as Update now), and the notification only goes out when that is done ("Downloaded and ready"); a manual check that finds a version downloads it too, without a notification. Skipped on a metered / roaming / near-cap connection (`NetworkInformation` connection cost), on Scoop, and for a non-release URL; one attempt per version per run (`g_prefetchTriedTag`), and a failure still announces (Install update then downloads). Install update / Update now while it runs waits for that same download; afterwards `DownloadAndVerifySetup` reuses the file in `%TEMP%\Phostide\update` (also after a restart) once it passes the signer and version checks again. Downloads land as `*.partial` and only get the Setup's name when complete. The folder is emptied at start and after a check when nothing is pending. `host.log` records `downloading in the background`, `downloaded and verified` or `verified Setup already downloaded`.

Notifications (`Toast.cpp`): real Windows toasts under AUMID `Doticca.Phostide`, which only Setup's Start menu shortcut registers (`ToastsAvailable` looks for `Programs\Phostide\Phostide.lnk`); portable / Scoop copies fall back to `Shell_NotifyIcon` balloons. Status messages use tag `status` and expire in 10 min; the update toast (tag `update`) has Install update / Later buttons and goes to Notification Center without a popup while `SHQueryUserNotificationState` is not accepting. An unpackaged app only hears clicks on the live popup by itself (none at all under Do Not Disturb), so clicks go through a COM toast activator: `kToastActivatorClsid` (`Toast.h`) is set on Setup's Start menu shortcut (`AppUserModelToastActivatorCLSID`) and registered per-user as `HKCU\Software\Classes\CLSID\{7D93B492-…}\LocalServer32` = `"…\Phostide.exe" -ToastActivated` (removed on uninstall). The running host serves it via `CoRegisterClassObject`; when Phostide is not running, a click starts it (`-ToastActivated -Embedding`) and the action still runs. Activations reach the window as `WM_TOAST_ACTIVATED`. Shortcuts from older Setups lack the CLSID and fall back to the in-process `Activated` event. `ShutdownHost` clears our toasts. `%TEMP%\Phostide\host.log` records start / exit, notifications shown, clicks, and the exception code of a crash. Inspect what Windows stored: `%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db` (tables `Notification`, `NotificationHandler`).

Settings › System › **Update now** (`UpdateInstall.cpp`) only downloads `Phostide-Setup-*.exe` from `https://github.com/teamdoticca/Phostide/releases/download/`, into `%TEMP%\Phostide\update`. It accepts the file only if its Authenticode signer equals the host's (an unsigned dev host requires `CN=Doticca SRL`) and its file version is newer than `kAppVersion`. Then it runs Setup with `/SILENT /SUPPRESSMSGBOXES /NORESTART /RELAUNCH=1 /LOG="%TEMP%\Phostide\setup.log"` and the host exits. `/RELAUNCH=1` makes Setup start Phostide at `ssDone` (silent mode skips the postinstall `[Run]` entry). Any failure opens the release page. When Explorer still maps an older TAP, Setup restarts it (8 s settle) before relaunching; the host never hooks an Explorer younger than 15 s (`kExplorerSettleMs`, logged as `explorer started recently; settling …`), because ixde in a warming Explorer fails for that process's lifetime and used to force a second shell restart. Testing the download against a real release from a dev build needs a build that reports an older version than that release.

Scoop installs (`…\apps\phostide\<version|current>\Phostide.exe`, see `IsScoopInstallPath`) never run Setup, so Scoop and Setup copies never mix. Scoop refuses to update a running app (its running-process check comes before the manifest's `pre_uninstall`), so Update now / Install update hand off to a hidden Windows PowerShell (`LaunchScoopUpdate`, script from `BuildScoopUpdateScript`): it waits for the host to exit, runs `<scoop root>\apps\scoop\current\bin\scoop.ps1 update phostide`, then starts `apps\phostide\current\Phostide.exe` again whatever the result (log: `%TEMP%\Phostide\scoop-update.log`; `host.log`: `handed to scoop update`). `PSModulePath` is dropped from its environment (one inherited from pwsh 7 breaks Scoop's `Get-FileHash`). A global Scoop install (no `apps\scoop` under that root) keeps the old hint "update with: scoop update phostide". To test: install an older version (`scoop install doticca/phostide@x.y.z`, then set `"bucket": "doticca"` in its `scoop-install.json`), drop a dev `Phostide.exe` in, start it with `PHOSTIDE_SETTINGS_DIR` holding a `settings.json` whose `pendingUpdateTag` is newer than `kAppVersion`, and post `WM_COMMAND` 310 (tray Install update) to the `PhostideTray` window.

## Scoop bucket

Source: `packaging/scoop/` (README + `bucket/phostide.json`), published as the `teamdoticca/scoop-bucket` repo. The manifest installs the signed portable zip; `pre_uninstall` runs `Phostide.exe /exit` (and on uninstall drops a `Run\Phostide` value that points into the Scoop dir), `post_install` restarts Phostide after an update that stopped it. After promoting a release: `.\scripts\update-scoop-manifest.ps1 -Version x.y.z` (downloads the release zip, rewrites version/url/hash), then copy `bucket/phostide.json` to the bucket repo.

`scripts/package-release.ps1 -InstallerOnly` rebuilds and signs just Setup from the existing signed stage (installer script fixes).

## Dev reinject ritual (fresh DLL)

Use when a new paint landed and Bound must be proven. Prefer this over guessing from a stale session.

1. Stop Phostide: `Get-Process Phostide -EA SilentlyContinue | Stop-Process -Force`
2. Restart Explorer (dev only):
   - `taskkill /F /IM explorer.exe`
   - wait until gone; `Start-Process explorer.exe`
3. Wait for `Shell_TrayWnd` (`FindWindow`), then **settle ~15 seconds** more (product bounce uses 15 s).
   - Rushing causes `ixde hr=0x80070490` → `ixde gave up` (can stick for that Explorer process lifetime — bounce again).
   - Prefer `Stop-Process` then a clean start, or tray Exit / `Phostide.exe /exit`, so the SingleInstance mutex is released; after Force-kill, confirm the next host actually stays up.
4. Ensure settings theme/intensity as needed under `%APPDATA%\Phostide\settings.json`.
5. The host copies the DLL itself to `%LOCALAPPDATA%\Phostide\tap\ExplorerTAP-<version>.dll` (+ `Themes.hlsl`). If Explorer still maps that file the copy is reused only when sizes match — bounce Explorer (step 2) after rebuilding the TAP at the same version.
   - A **signed** `Phostide.exe` refuses to inject a TAP that is not signed by the same publisher (`inject.log`: `TAP signature …`). Unsigned dev builds skip the check.
6. **Clear** `%TEMP%\Phostide\tap.log` before launch (stale “Bound fill” lines false-positive).
7. Start `out\Release\Phostide.exe`.
8. Poll `%TEMP%\Phostide\tap.log` (**Unicode**) for:
   - `ixde succeeded`
   - `Bound fill <W>x<H>` with real size (e.g. `2560x48`, not `8x8` alone)
9. Confirm event: `Local\Phostide.TAP.Bound` is **SET** (`OpenEvent` + signaled).

Also useful: `%TEMP%\Phostide\inject.log` (`copied versioned dll`, `TAP signature ok`, `hook ok`, `ready wait=…`, `copy failed`). Logs and `tap.version` stay under `%TEMP%\Phostide\`; only the loaded DLL copies moved to `%LOCALAPPDATA%`.

### Log path pitfall

TAP logs live under **`%TEMP%\Phostide\`**, not `%TEMP%\tap.log`. Searching the wrong path looks “empty” while inject is fine.

### Soft Bound note

A later `Bound fill 8x8` can appear after a good `2560x48` bind; if `Local\Phostide.TAP.Bound` stays SET, treat the large bind as success.

## Theme paint lessons (do not regress)

- **No sideways hue/star marquee** — feels like a ticker, not atmosphere (Rainbow / Space).
- **Snow-like vertical particle fall** is wrong for Space; use radial / toward-camera motion.
- **Cinematic loops:** forward-only; no camera rewind; no fade-in at phase wrap.
- **Full-bar every-pixel paint** for OLED anti burn-in.
- Pass `TaskbarEdge` for edge-aware thickness mapping.
- Calm time scale often `tCalm = t * ~0.18–0.22`.

## Theme paint note

Sea Waves and Space were unlocked to match marketing preview assets (`site/public/themes/*.png` / `*.webm`). Prefer retuning toward those targets over inventing a new look; keep Gerstner + forward cinematic loop constraints.

## Quick “theme=N live?” check

```powershell
Get-Content "$env:APPDATA\Phostide\settings.json"
Get-Content "$env:TEMP\Phostide\tap.log" -Tail 15 -Encoding Unicode
# Bound event SET?
```

Then visually confirm the taskbar theme.
