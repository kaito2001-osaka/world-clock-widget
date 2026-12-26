<div align="center">

<img src="icons/worldclock-256.png" width="120" alt="World Clock Gadget">

# World Clock Gadget

**A lightweight Windows desktop gadget that shows multiple time zones at a glance**

Inspired by the Windows 7 desktop gadgets: a translucent panel listing the time in
cities around the world, with DST handled by Windows' own time zones.

[日本語](README.ja.md) · [Install](#install) · [Usage](#usage) · [Settings](#settings) · [Build](#building-from-source)

<img src="docs/digital-horizontal.png" width="620" alt="Digital, horizontal layout">

</div>

---

## Features

- 🌍 **Multiple cities at once** — IANA names, with offsets and **DST from Windows' own time zones** — the same data as the taskbar clock, kept current by Windows Update
- 🕘 **Digital or analog** — analog faces go **light for AM, dark for PM**, so day/night reads instantly
- ↔️ **Vertical or horizontal** layout
- 📅 **Fully customizable date format** — from `Tue, Aug 4` to `2026-08-04`
- 🪶 **Tiny resident footprint** — the always-on process is C++/Win32/Direct2D (400 KB exe, no .NET)
- 🎨 **Translucent and frameless** — drag to move, adjustable opacity
- 🪟 **Sits behind other windows** by default, and stays out of the taskbar and Alt-Tab
- ⚙️ **Windows 11-style settings app** with Fluent design and Revert / OK / Cancel / Apply
- 🚀 **Launch at Windows startup** (no admin rights required)
- 🌐 **English and Japanese UI** — follows the Windows display language automatically

<div align="center">
<img src="docs/digital-vertical.png" height="300" alt="Digital, vertical">
&nbsp;&nbsp;
<img src="docs/analog-horizontal.png" height="300" alt="Analog, horizontal">
</div>

---

## Install

### Installer (recommended)

1. **[Download `WorldClockGadget-Setup.exe` from Releases](../../releases/latest)**
2. Double-click to run

That's it. Note that:

- **No admin rights needed** — it installs per-user into `%LOCALAPPDATA%\Programs\WorldClockGadget`
- **No .NET install needed** — the runtime is bundled with the settings app
- The installer optionally creates a desktop icon
- Launch at Windows startup is turned on and off in the settings app. If you chose it in the
  installer of 1.2.0 or earlier, upgrading removes that shortcut, so turn it back on in Settings

> [!NOTE]
> The app is unsigned (a personal project), so **Microsoft Defender SmartScreen** may warn you
> on first run. Choose "More info" → "Run anyway" to continue.

### Requirements

| Item | Requirement |
|---|---|
| OS | Windows 10 (1809+) / **Windows 11 recommended** |
| Architecture | x64 |
| Runtime | **None** — the gadget is dependency-free and .NET ships with the settings app |

> On Windows 11 22H2+ the settings app uses the Mica backdrop. On Windows 10 it falls back to a
> plain background; all functionality is identical.

### Uninstall

Use any of these:

1. **Settings > Apps > Installed apps** → "World Clock Gadget"
2. **Start menu** → "World Clock Gadget をアンインストールする"
3. `unins000.exe` in the install folder

The uninstaller closes the running app automatically. At the end it asks whether to also delete
your settings — answer "No" to keep your cities and preferences for a future reinstall.

---

## Usage

| Action | Result |
|---|---|
| **Drag** | Move the gadget (position is saved and restored on next launch) |
| **Right-click** | Menu: Settings / Always on top / Lock position / Exit |

By default the gadget **can be covered by other windows**, matching the original Windows 7 gadget
behavior. Enable "Always on top" from the right-click menu or the settings app if you want it
permanently visible.

It never appears in the taskbar or Alt-Tab. To close it, right-click → Exit.

---

## Settings

**Right-click the gadget → "Settings…"** to open the settings app.

<div align="center">
<img src="docs/settings.png" width="460" alt="Settings app">
</div>

### How the buttons work

Settings are written to disk, and the gadget watches that file and reloads instantly. So
"apply", "save", and "take effect" all happen at the same moment.

| Button | Behavior |
|---|---|
| **Revert** | Undo changes made in this window, save the opening settings, and apply them to the gadget. The window stays open. |
| **OK** | Save, apply to the gadget, and close |
| **Cancel** | Close without saving (already-applied changes stay applied) |
| **Apply** | Save and apply, but keep the window open |

Use **Apply** to preview changes to opacity or size on the gadget. Until you close Settings,
**Revert** undoes all your changes at once, even after several clicks on **Apply**. It also
discards unsaved edits and restores the startup setting. Changes to “Always on top” and
“Lock position” made from the gadget's right-click menu are preserved.

**Revert** is available while changes applied in this window remain. It stays disabled
if Settings could not read an existing `config.json` when it opened.

### What you can configure

- **Cities** — add, remove, reorder. Pick from a list of major cities, or type any IANA name (e.g. `Asia/Tokyo`)
- **Display mode** — digital or analog
- **Layout** — vertical or horizontal
- **12/24-hour**, **date and weekday**, **seconds**
- **Date format** — presets plus free-form input (see below)
- **Size** — small / medium / large
- **Opacity** — 10–100%
- **Always on top**, **lock position**, **launch at Windows startup**

### Date format

Pick a preset or write your own; the settings app previews it live.

| Token | Meaning | Example |
|---|---|---|
| `yyyy` / `yy` | Year (4- or 2-digit) | `2026` / `26` |
| `MMMM` / `MMM` | Month name (full / short) | `August` / `Aug` |
| `MM` / `M` | Month number (padded / plain) | `08` / `8` |
| `dddd` / `ddd` | Weekday (full / short) | `Tuesday` / `Tue` |
| `dd` / `d` | Day (padded / plain) | `04` / `4` |
| `aaaa` / `aaa` | Japanese weekday | `火曜日` / `火` |

Every other character passes through literally.

```
"ddd, MMM d"          →  Tue, Aug 4
"yyyy-MM-dd"          →  2026-08-04
"yyyy年M月d日 (aaa)"  →  2026年8月4日 (火)
```

### Config file location

Everything lives in `%APPDATA%\WorldClockGadget\`. Editing it by hand works too — changes apply
immediately.

```jsonc
// config.json — owned by the settings app
{
  "cities": [
    { "label": "Tokyo",    "tz": "Asia/Tokyo" },
    { "label": "New York", "tz": "America/New_York" }
  ],
  "displayMode": "digital",   // "digital" | "analog"
  "layout": "vertical",       // "vertical" | "horizontal"
  "hourFormat": 24,           // 12 | 24
  "showDate": true,
  "dateFormat": "ddd, MMM d",
  "showSeconds": false,
  "size": "medium",           // "small" | "medium" | "large"
  "opacity": 85,              // 0-100
  "alwaysOnTop": false,
  "lockPosition": false,
  "launchAtStartup": false,
  "theme": "dark"
}
```

`state.json` holds the window position and is owned by the gadget itself.

---

## Building from source

### Prerequisites

- **Visual Studio 2022 / 2026** with the C++ desktop workload (MSVC v14.3x+, Windows SDK)
- **[.NET 10 SDK](https://dotnet.microsoft.com/download/dotnet/10.0)** — `winget install Microsoft.DotNet.SDK.10`
- **[Inno Setup 6](https://jrsoftware.org/isdl.php)** (only to build the installer) — `winget install JRSoftware.InnoSetup`

### Build

```bat
build_all.cmd
```

Puts both executables side by side in `dist\` — that layout is what lets the gadget's
"Settings…" menu launch the settings app.

```bat
make_installer.cmd
```

Produces `dist_installer\WorldClockGadget-Setup.exe` (single file, ~50 MB).
The installer bundles the .NET runtime, so an installed settings app keeps the runtime it was built with.
When .NET ships a security update, update the SDK, rebuild the installer, and distribute it again.

Individual targets:

```bat
build_clock.cmd                        REM C++ gadget only
dotnet build src\settings -c Release   REM settings app only
```

The gadget links the CRT statically so that it runs without the VC++ redistributable.
`build_all.cmd`, `make_installer.cmd` and `build_clock.cmd` check with `tools\check-static-crt.cmd`
that the built gadget imports no dynamic CRT DLL (`VCRUNTIME140.dll` and the like), and fail if it does.

### Measuring (for developers)

The gadget draws once a second, so comparing its process CPU time over a few minutes is noise.
Render-path changes are measured with the benchmark, and memory with the footprint script.

```bat
run_bench.cmd                  REM per-phase timing table
run_bench.cmd --frames 300     REM more frames per row
```

`WorldClockBench` drives the real renderer against a hidden layered window with synthetic time,
1 s per frame. Each row is one configuration (digital/analog × vertical/horizontal × seconds ×
size × DPI 96/144/192 × 4/8 cities). It prints the surface size, the median and p95 of
`UpdateFrame`, `BeginDraw`…`GetDC` (rasterization included), `CopyPixels` and the present
(`UpdateLayeredWindow`, `ReleaseDC`, `EndDraw`), the `operator new` calls per frame, and the CPU
cycles per frame (all threads / the render thread only). The times are as the render thread sees
them, so work handed to other threads shows only in the cycles. The timing hooks exist only in
the benchmark's own build of `Renderer.cpp` (`WORLDCLOCK_BENCH`); the product exe is unaffected.

**Golden buffers** — rendering changes must not change the output. The benchmark saves the
presented buffer (premultiplied BGRA, alpha included) for a fixed time and set of configurations,
and compares it byte for byte. Output depends on the installed fonts and DirectWrite, so goldens
are not committed: generate them on `main`, then check on your branch.

```bat
git checkout main
run_bench.cmd --write-golden   REM writes build\golden\*.bgra
git checkout <your-branch>
run_bench.cmd --check-golden   REM exit code 1 and *.actual.bgra on a mismatch
```

**Incremental redraw check** — a steady-state frame repaints only each city's clock line (or
face). `run_bench.cmd --check-incremental` runs, for each golden configuration, one renderer
drawing incrementally next to one forced to redraw everything, and compares the buffers byte for
byte after every frame. The synthetic time crosses midnight and noon, jumps days ahead and goes
back an hour. It needs no goldens. On a mismatch it exits with 1 and writes both frames to
`build\golden` as `*.incremental.bgra` / `*.full.bgra`.

**Text format failure check** — `run_bench.cmd --check-format-failure` makes DirectWrite text
format creation fail for each golden configuration, then reloads the config and changes the DPI.
Both must report the failure, the next frame must match the previous one byte for byte, and the
config must apply once creation works again. It needs no goldens.

**Release check** — while the gadget stays hidden (locked, display off, disconnected) for a
minute, it releases the device, the surface and the cached faces. `run_bench.cmd --check-release`
releases them for each golden configuration, changes the config and the DPI meanwhile (neither may
rebuild the device), resumes days later, and compares the rebuilt frame and the next incremental
one byte for byte with a renderer that never released anything. It also repeats the release 20
times, fails if handles grow, and prints the rebuild time. It needs no goldens.
`run_bench.cmd --measure-release analog` (or `digital`) measures what one release frees in a fresh
process; a run of renderers in one process leaves the heap too uneven to see it. Run it a few
times and take the median.

**Trim after a full redraw** — in digital mode, when no city's steady frame repaints a rounded
corner, the gadget trims WARP after each full redraw: the memory the rounded background took is
idle until the next one. `run_bench.cmd --measure-trim digital` (or `analog`, where nothing is
trimmed) prints private bytes after the start and after a later full redraw, and the full redraw's
time with and without the trim; add `--skip-trim` for the same run without it. Run each a few times
and compare the medians. The bench carries the gadget's manifest, since under the default heap the
memory WARP frees stays committed and neither this nor `--measure-release` would see it.

**Resident footprint** — start the gadget, leave it for 5 minutes, then take 3 samples one minute
apart and compare the medians.

```powershell
.\tools\measure-footprint.ps1             # private bytes, working set, threads, handles, CPU ms/s
.\tools\measure-footprint.ps1 -Modules    # plus the loaded DLLs
```

---

## Architecture

The project is **deliberately split into two processes**. This is its central design decision.

| Component | Stack | Role | Resident |
|---|---|---|---|
| **WorldClockGadget** | C++20 / Win32 / Direct2D / DirectWrite | The only always-running process; draws the clocks | Yes |
| **WorldClockSettings** | C# / .NET 10 / WPF + [WPF-UI](https://github.com/lepoco/wpfui) | Edits settings on demand, exits when closed | No |

### Why split it

"Minimal always-on resource usage" and "a modern Windows 11 Settings-grade look" cannot be
satisfied by one framework: the first demands raw C++/Win32, the second demands WinUI/Fluent.

Since only the gadget is resident, keeping **the gadget lean in C++ and isolating the modern UI in
a separate, occasionally-opened process** satisfies both. The settings app costs tens of megabytes
only while it is open — never as a standing cost.

### How the processes talk

There is no fast IPC. They communicate **through files**:

```
Settings app ──writes──> config.json ──file watch──> Gadget (reloads, applies instantly)
Gadget ──writes──> state.json (window position)
```

The files are **split by owner** so the two writers never conflict (`config.json` belongs to the
settings app, `state.json` to the gadget). Writes are **atomic** via a temp file plus rename, and
the gadget watches the directory with `ReadDirectoryChangesW`.

### Implementation notes

- **Translucency, rounded corners, clean edges** — Direct2D renders into a **GDI-compatible
  premultiplied-BGRA bitmap**, whose DC is handed to `UpdateLayeredWindow` for true per-pixel alpha.
  (`ID2D1DCRenderTarget` **drops the alpha channel**, which renders the window fully transparent,
  so it is not used.)
- **Software rendering threads** — the renderer creates its own Direct3D 11 WARP device with
  `D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS`,
  which turns off WARP's worker threads. The ten or so threads that stayed resident to draw once a
  second, and their memory, are gone, and a frame takes fewer CPU cycles.
- **DST correctness** — cities are stored as IANA identifiers, mapped to Windows time zones with
  CLDR's table (`tools/gen-windows-zones.ps1`), and converted with that zone's rules for the year,
  dynamic DST included. These are the registry time zones the taskbar clock uses, which Windows
  Update keeps current. `std::chrono`'s time zones are not used: MSVC builds them from the ICU data
  in `icu.dll`, which Windows has left at tz 2022g.
- **Stable layout** — text is measured using the widest digit glyph, so the panel does not jitter
  as the seconds tick over.
- **Per-Monitor DPI v2** in both processes.
- **Update cadence** — minute resolution by default, per-second only when seconds are shown.
- **Statically linked CRT** — a dynamic CRT would require the VC++ redistributable (which **needs
  admin rights**) on target machines, so the gadget links `/MT` and ships dependency-free.

### Project layout

```
src/clock/                  C++ gadget
  main.cpp                    entry point (wWinMain only)
  GadgetWindow.{hpp,cpp}      window, menu, dragging, timer, file watching
  Renderer.{hpp,cpp}          Direct2D rendering (digital / analog)
  TimeEngine.{hpp,cpp}        time zone / DST computation on Windows' time zones
  WindowsZoneMap.{hpp,cpp}    IANA -> Windows zone table (generated from CLDR)
  Config.{hpp,cpp}            config.json / state.json I/O
  Startup.{hpp,cpp}           launch-at-startup registration
  json.hpp                    minimal dependency-free JSON parser
  bench/                      render benchmark and golden buffers (run_bench.cmd)
src/settings/               C# WPF settings app
tools/                      developer scripts (resident footprint measurement, static CRT check)
installer/                  Inno Setup script
icons/                      application icons
```

---

## Roadmap

Possible future additions:

- [ ] Custom colors and themes (currently a single dark translucent theme) — [#106](https://github.com/kaito2001-osaka/world-clock-widget/issues/106)
- [ ] Multiple gadget instances (currently one panel with many cities) — [#107](https://github.com/kaito2001-osaka/world-clock-widget/issues/107)

## License

[MIT License](LICENSE) © 2026 Kaito Ito

Icon designed with [Claude](https://claude.ai) Design.
