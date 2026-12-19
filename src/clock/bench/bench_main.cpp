// WorldClockBench -- measures the render path and checks its output.
//
//   WorldClockBench [--frames N]            per-phase timing table
//   WorldClockBench --write-golden [--golden-dir DIR]
//   WorldClockBench --check-golden [--golden-dir DIR]
//   WorldClockBench --check-incremental [--golden-dir DIR]
//   WorldClockBench --check-format-failure
//   WorldClockBench --check-release
//   WorldClockBench --measure-release digital|analog
//   WorldClockBench --measure-trim digital|analog [--skip-trim]
//   WorldClockBench --measure-face-cache medium|large [--force-cache]
//
// The gadget draws at 1 Hz, so its process CPU time over a few minutes is
// noise. This drives the real Renderer against a hidden layered window with
// synthetic time, as fast as it will go, and times each phase of a frame with
// QPC through the WORLDCLOCK_BENCH hooks in Renderer.cpp.
//
// Goldens are the presented frame (premultiplied BGRA, alpha included) for a
// fixed time and config. A screen capture cannot see alpha; these can. They
// depend on the installed fonts and DirectWrite, so they are generated
// locally from main and checked on a branch rather than committed.
//
// --check-incremental needs no goldens: it renders a timeline that crosses
// midnight and noon both incrementally and with a full redraw on every frame,
// and compares the two after each frame; then flips the seconds and does it
// again. On a mismatch it writes both frames, in the golden format, to the
// golden directory.
#include <windows.h>
#include <psapi.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "BenchStats.hpp"
#include "Config.hpp"
#include "Renderer.hpp"

using namespace std::chrono;

// ---- heap allocation counting ----------------------------------------------
// Replacing the global operator new counts every allocation made through it in
// this exe: ours, std containers', the CRT's. Direct2D and DirectWrite live in
// their own DLLs with their own heaps and are not counted -- which is the
// point: the number is the allocations our code could avoid.

namespace {
std::atomic<unsigned long long> g_allocs{ 0 };

void* CountedMalloc(size_t n) {
    ++g_allocs;
    return std::malloc(n ? n : 1);
}
void* CountedAlignedMalloc(size_t n, std::align_val_t a) {
    ++g_allocs;
    return _aligned_malloc(n ? n : 1, static_cast<size_t>(a));
}
} // namespace

void* operator new(size_t n) {
    if (void* p = CountedMalloc(n)) return p;
    throw std::bad_alloc();
}
void* operator new[](size_t n) {
    if (void* p = CountedMalloc(n)) return p;
    throw std::bad_alloc();
}
void* operator new(size_t n, const std::nothrow_t&) noexcept   { return CountedMalloc(n); }
void* operator new[](size_t n, const std::nothrow_t&) noexcept { return CountedMalloc(n); }
void operator delete(void* p) noexcept                           { std::free(p); }
void operator delete[](void* p) noexcept                         { std::free(p); }
void operator delete(void* p, size_t) noexcept                   { std::free(p); }
void operator delete[](void* p, size_t) noexcept                 { std::free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept    { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept  { std::free(p); }

void* operator new(size_t n, std::align_val_t a) {
    if (void* p = CountedAlignedMalloc(n, a)) return p;
    throw std::bad_alloc();
}
void* operator new[](size_t n, std::align_val_t a) {
    if (void* p = CountedAlignedMalloc(n, a)) return p;
    throw std::bad_alloc();
}
void* operator new(size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    return CountedAlignedMalloc(n, a);
}
void* operator new[](size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    return CountedAlignedMalloc(n, a);
}
void operator delete(void* p, std::align_val_t) noexcept                 { _aligned_free(p); }
void operator delete[](void* p, std::align_val_t) noexcept               { _aligned_free(p); }
void operator delete(void* p, size_t, std::align_val_t) noexcept         { _aligned_free(p); }
void operator delete[](void* p, size_t, std::align_val_t) noexcept       { _aligned_free(p); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept   { _aligned_free(p); }
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept { _aligned_free(p); }

namespace {

// ---- configurations ---------------------------------------------------------

// 03:29:47 UTC mixes AM and PM cities, so both analog palettes are drawn, and
// no city crosses midnight for several minutes (Sao Paulo is the closest, at
// 00:29), so the date line stays put while a row is being timed. A non-zero
// second puts the second hand somewhere other than under the minute hand.
const system_clock::time_point kStart =
    sys_days{ year{ 2026 } / January / 15 } + hours{ 3 } + minutes{ 29 } + seconds{ 47 };

constexpr int kWarmupFrames = 5;   // the first frame also creates the surface

std::vector<CityEntry> Cities(int count) {
    // DefaultConfig's four, then four more spread across the day.
    std::vector<CityEntry> c = DefaultConfig().cities;
    const CityEntry more[] = {
        { "Sydney",    "Australia/Sydney" },
        { "Dubai",     "Asia/Dubai" },
        { "São Paulo", "America/Sao_Paulo" },
        { "Kolkata",   "Asia/Kolkata" },
    };
    for (const CityEntry& e : more) c.push_back(e);
    c.resize((size_t)count);
    return c;
}

struct Case {
    DisplayMode mode;
    LayoutDir   layout;
    bool        showSeconds;
    SizeClass   size;
    UINT        dpi;
    int         cities;
    int         hourFormat;
};

const char* ModeName(DisplayMode m)   { return m == DisplayMode::Analog ? "analog" : "digital"; }
const char* LayoutName(LayoutDir l)   { return l == LayoutDir::Horizontal ? "horizontal" : "vertical"; }
const char* SizeName(SizeClass s) {
    switch (s) {
        case SizeClass::Small: return "small";
        case SizeClass::Large: return "large";
        default:               return "medium";
    }
}

Config MakeConfig(const Case& c) {
    Config cfg = DefaultConfig();
    cfg.cities      = Cities(c.cities);
    cfg.displayMode = c.mode;
    cfg.layout      = c.layout;
    cfg.showSeconds = c.showSeconds;
    cfg.size        = c.size;
    cfg.hourFormat  = c.hourFormat;
    return cfg;
}

const DisplayMode kModes[]   = { DisplayMode::Digital, DisplayMode::Analog };
const LayoutDir   kLayouts[] = { LayoutDir::Vertical, LayoutDir::Horizontal };
const bool        kSeconds[] = { false, true };
const SizeClass   kSizes[]   = { SizeClass::Small, SizeClass::Medium, SizeClass::Large };
const UINT        kDpis[]    = { 96, 144, 192 };

// The timing matrix: every display option that changes the work per frame.
std::vector<Case> TimingCases() {
    std::vector<Case> out;
    for (DisplayMode m : kModes)
        for (LayoutDir l : kLayouts)
            for (bool s : kSeconds)
                for (SizeClass z : kSizes)
                    for (UINT d : kDpis)
                        for (int n : { 4, 8 })
                            out.push_back({ m, l, s, z, d, n, 24 });
    return out;
}

// The golden set: four cities only (eight adds bytes, not code paths), but
// both clock formats for digital, since 12-hour text takes its own path.
std::vector<Case> GoldenCases() {
    std::vector<Case> out;
    for (DisplayMode m : kModes)
        for (LayoutDir l : kLayouts)
            for (bool s : kSeconds)
                for (SizeClass z : kSizes)
                    for (UINT d : kDpis) {
                        out.push_back({ m, l, s, z, d, 4, 24 });
                        if (m == DisplayMode::Digital) out.push_back({ m, l, s, z, d, 4, 12 });
                    }
    return out;
}

std::string GoldenName(const Case& c) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "%s-%s-%s-%s-%udpi", ModeName(c.mode), LayoutName(c.layout),
                  c.showSeconds ? "sec" : "nosec", SizeName(c.size), c.dpi);
    std::string name = buf;
    if (c.mode == DisplayMode::Digital) name += c.hourFormat == 12 ? "-12h" : "-24h";
    return name;
}

// ---- driving the renderer ---------------------------------------------------

HWND CreateHiddenLayeredWindow() {
    const wchar_t kClass[] = L"WorldClockBenchWindow";
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = DefWindowProcW;
    wc.hInstance     = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    // Same styles as the gadget, never shown.
    return CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass,
                           L"WorldClockBench", WS_POPUP, 0, 0, 240, 200,
                           nullptr, nullptr, wc.hInstance, nullptr);
}

// A fresh Renderer per case, so no case's output depends on the one before.
bool Setup(Renderer& r, HWND hwnd, const Case& c) {
    return r.Init(hwnd, MakeConfig(c)) && r.OnDpiChanged(c.dpi);
}

bool FrameComplete(const Renderer::BenchStamps& s) {
    for (LONGLONG t : s.t)
        if (t == 0) return false;
    return true;
}

struct PhaseSamples {
    std::vector<double> update, draw, copy, present, total, allocs;
};

void PrintHeader(int frames) {
    std::printf("WorldClockBench: %d frames per row after %d warm-up frames, 1 s apart from "
                "2026-01-15 03:29:47 UTC\n", frames, kWarmupFrames);
    std::printf("Times in microseconds, median / p95. Allocations: operator new calls per frame, "
                "median / max.\n");
    std::printf("CPU: thousands of cycles per frame, mean over the row, in all threads / in this "
                "one.\nThe first includes work the renderer hands to other threads; the times "
                "do not show it.\n\n");
    std::printf("%-7s %-10s %-5s %-6s %3s %3s %11s %6s | %15s %15s %15s %15s %15s | %9s | %15s\n",
                "mode", "layout", "sec", "size", "dpi", "cty", "surface", "KiB",
                "UpdateFrame", "Begin..GetDC", "CopyPixels", "Present", "total", "allocs",
                "kcycles");
}

int RunTiming(HWND hwnd, int frames) {
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    const double usPerTick = 1e6 / (double)freq.QuadPart;

    PrintHeader(frames);
    int failures = 0;
    for (const Case& c : TimingCases()) {
        Renderer r;
        if (!Setup(r, hwnd, c)) {
            std::printf("%-7s %-10s: renderer init failed\n", ModeName(c.mode), LayoutName(c.layout));
            ++failures;
            continue;
        }

        system_clock::time_point now = kStart;
        for (int i = 0; i < kWarmupFrames; ++i, now += seconds{ 1 }) r.Render(now);

        PhaseSamples ps;
        for (auto* v : { &ps.update, &ps.draw, &ps.copy, &ps.present, &ps.total, &ps.allocs })
            v->reserve((size_t)frames);   // so the bench's own bookkeeping is not counted

        // Cycles rather than time, so that work spread over several threads
        // counts in full.
        ULONG64 procCycles0 = 0, threadCycles0 = 0;
        QueryProcessCycleTime(GetCurrentProcess(), &procCycles0);
        QueryThreadCycleTime(GetCurrentThread(), &threadCycles0);

        int incomplete = 0;
        for (int i = 0; i < frames; ++i, now += seconds{ 1 }) {
            const unsigned long long before = g_allocs.load();
            r.Render(now);
            const unsigned long long after = g_allocs.load();

            const Renderer::BenchStamps& s = r.BenchLastFrame();
            if (!FrameComplete(s)) { ++incomplete; continue; }
            ps.update.push_back((double)(s.t[1] - s.t[0]) * usPerTick);
            ps.draw.push_back((double)(s.t[3] - s.t[2]) * usPerTick);
            ps.copy.push_back((double)(s.t[4] - s.t[3]) * usPerTick);
            ps.present.push_back((double)(s.t[5] - s.t[4]) * usPerTick);
            ps.total.push_back((double)(s.t[5] - s.t[0]) * usPerTick);
            ps.allocs.push_back((double)(after - before));
        }

        ULONG64 procCycles1 = 0, threadCycles1 = 0;
        QueryProcessCycleTime(GetCurrentProcess(), &procCycles1);
        QueryThreadCycleTime(GetCurrentThread(), &threadCycles1);

        const SIZE sz = r.BenchSurface();
        char surface[24];
        std::snprintf(surface, sizeof surface, "%ldx%ld", sz.cx, sz.cy);
        std::printf("%-7s %-10s %-5s %-6s %3u %3d %11s %6lld |",
                    ModeName(c.mode), LayoutName(c.layout), c.showSeconds ? "on" : "off",
                    SizeName(c.size), c.dpi, c.cities, surface,
                    (long long)sz.cx * sz.cy * 4 / 1024);
        for (const std::vector<double>* v : { &ps.update, &ps.draw, &ps.copy, &ps.present, &ps.total })
            std::printf(" %7.1f/%7.1f", Percentile(*v, 0.5), Percentile(*v, 0.95));
        std::printf(" | %4.0f/%4.0f", Percentile(ps.allocs, 0.5), Percentile(ps.allocs, 1.0));
        std::printf(" | %7.0f/%7.0f", (double)(procCycles1 - procCycles0) / frames / 1000.0,
                    (double)(threadCycles1 - threadCycles0) / frames / 1000.0);
        if (incomplete) {
            std::printf("  %d frame(s) returned early", incomplete);
            ++failures;
        }
        std::printf("\n");
        r.Shutdown();
    }

    if (failures) std::printf("\n%d row(s) FAILED\n", failures);
    return failures ? 1 : 0;
}

// ---- goldens ----------------------------------------------------------------

// Renders the golden frame for `c` and returns it as a whole golden file.
bool RenderGolden(HWND hwnd, const Case& c, std::vector<uint8_t>& file) {
    Renderer r;
    if (!Setup(r, hwnd, c)) return false;
    r.Render(kStart);
    r.Render(kStart);   // the frame from a surface that already exists
    const SIZE sz = r.BenchSurface();
    const bool ok = FrameComplete(r.BenchLastFrame()) && r.BenchPixels();
    if (ok) {
        GoldenHeader h{ (uint32_t)sz.cx, (uint32_t)sz.cy, (uint32_t)sz.cx * 4 };
        file = EncodeGoldenHeader(h);
        const uint8_t* px = static_cast<const uint8_t*>(r.BenchPixels());
        file.insert(file.end(), px, px + (size_t)h.stride * h.height);
    }
    r.Shutdown();
    return ok;
}

bool WriteFileBytes(const std::filesystem::path& p, const std::vector<uint8_t>& bytes) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
    return (bool)f;
}

bool ReadFileBytes(const std::filesystem::path& p, std::vector<uint8_t>& bytes) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

int RunGoldens(HWND hwnd, const std::filesystem::path& dir, bool write) {
    std::error_code ec;
    if (write) std::filesystem::create_directories(dir, ec);

    int failures = 0, matched = 0;
    unsigned long long totalBytes = 0;
    for (const Case& c : GoldenCases()) {
        const std::string name = GoldenName(c);
        const std::filesystem::path path = dir / (name + ".bgra");

        std::vector<uint8_t> actual;
        if (!RenderGolden(hwnd, c, actual)) {
            std::printf("FAIL  %s: render failed\n", name.c_str());
            ++failures;
            continue;
        }
        totalBytes += actual.size();

        if (write) {
            if (!WriteFileBytes(path, actual)) {
                std::printf("FAIL  %s: could not write %ls\n", name.c_str(), path.c_str());
                ++failures;
            }
            continue;
        }

        std::vector<uint8_t> expected;
        if (!ReadFileBytes(path, expected)) {
            std::printf("FAIL  %s: no golden at %ls\n", name.c_str(), path.c_str());
            ++failures;
            continue;
        }
        const auto eh = DecodeGoldenHeader(expected.data(), expected.size());
        const auto ah = DecodeGoldenHeader(actual.data(), actual.size());
        const std::filesystem::path actualPath = dir / (name + ".actual.bgra");
        if (!eh) {
            std::printf("FAIL  %s: golden file is malformed\n", name.c_str());
            ++failures;
        } else if (eh->width != ah->width || eh->height != ah->height) {
            std::printf("FAIL  %s: size %ux%u, golden %ux%u\n", name.c_str(),
                        ah->width, ah->height, eh->width, eh->height);
            WriteFileBytes(actualPath, actual);
            ++failures;
        } else {
            const BufferDiff d = CompareBuffers(expected.data() + kGoldenHeaderBytes,
                                                actual.data() + kGoldenHeaderBytes,
                                                actual.size() - kGoldenHeaderBytes);
            if (d.differingBytes == 0) {
                ++matched;
                std::filesystem::remove(actualPath, ec);   // stale from an earlier failure
                continue;
            }
            std::printf("FAIL  %s: %zu byte(s) differ, first at pixel (%zu, %zu) channel %c\n",
                        name.c_str(), d.differingBytes,
                        (d.firstOffset % ah->stride) / 4, d.firstOffset / ah->stride,
                        "BGRA"[d.firstOffset % 4]);
            WriteFileBytes(actualPath, actual);
            ++failures;
        }
    }

    const size_t count = GoldenCases().size();
    if (write)
        std::printf("Wrote %zu golden(s), %.1f MiB, to %ls\n", count - (size_t)failures,
                    (double)totalBytes / (1024.0 * 1024.0), dir.c_str());
    else
        std::printf("%d of %zu golden(s) match byte for byte (%ls)\n", matched, count, dir.c_str());
    if (failures) std::printf("%d FAILED\n", failures);
    return failures ? 1 : 0;
}

// ---- incremental vs full redraw ----------------------------------------------

// A timeline that keeps one renderer on incremental frames through the cases
// where it must fall back to a full redraw, or must not need to.
std::vector<system_clock::time_point> IncrementalTimeline() {
    std::vector<system_clock::time_point> t;
    auto run = [&](system_clock::time_point from, int frames) {
        for (int i = 0; i < frames; ++i) t.push_back(from + seconds{ i });
    };
    const sys_days day = sys_days{ year{ 2026 } / January / 15 };
    run(kStart, 30);                                         // steady state
    run(day + hours{ 14 } + minutes{ 59 } + seconds{ 45 }, 30);   // Tokyo midnight: date line
    run(day + hours{ 2 } + minutes{ 59 } + seconds{ 45 }, 30);    // Tokyo noon: AM/PM face
    run(day + days{ 3 } + hours{ 2 } + minutes{ 59 } + seconds{ 58 }, 4);   // resume days later
    run(day + days{ 3 } + hours{ 1 } + minutes{ 59 } + seconds{ 58 }, 4);   // clock set back
    return t;
}

// Renders the timeline twice side by side, once incrementally and once with a
// full redraw forced on every frame, and requires the presented frames to match
// byte for byte after every frame.
int RunIncrementalCheck(HWND hwnd, const std::filesystem::path& dumpDir) {
    const std::vector<system_clock::time_point> timeline = IncrementalTimeline();
    int failures = 0, matched = 0;
    for (const Case& c : GoldenCases()) {
        const std::string name = GoldenName(c);
        Renderer inc, full;
        if (!Setup(inc, hwnd, c) || !Setup(full, hwnd, c)) {
            std::printf("FAIL  %s: renderer init failed\n", name.c_str());
            ++failures;
            continue;
        }
        // The timeline, then again after a reload that flips the seconds: the
        // face cache is kept with seconds and not without (#103), so this
        // crosses from one to the other in both directions over the set.
        Case flipped = c;
        flipped.showSeconds = !c.showSeconds;
        bool ok = true;
        for (size_t f = 0; f < 2 * timeline.size() && ok; ++f) {
            if (f == timeline.size() &&
                (!inc.SetConfig(MakeConfig(flipped)) || !full.SetConfig(MakeConfig(flipped)))) {
                std::printf("FAIL  %s: reload with seconds %s failed\n", name.c_str(),
                            flipped.showSeconds ? "on" : "off");
                ok = false;
                break;
            }
            inc.Render(timeline[f % timeline.size()]);
            full.BenchForceFullRedraw();
            full.Render(timeline[f % timeline.size()]);

            const SIZE sz = inc.BenchSurface();
            const SIZE fsz = full.BenchSurface();
            if (!FrameComplete(inc.BenchLastFrame()) || !FrameComplete(full.BenchLastFrame())) {
                std::printf("FAIL  %s: frame %zu returned early\n", name.c_str(), f);
                ok = false;
            } else if (sz.cx != fsz.cx || sz.cy != fsz.cy) {
                std::printf("FAIL  %s: frame %zu size %ldx%ld, full redraw %ldx%ld\n",
                            name.c_str(), f, sz.cx, sz.cy, fsz.cx, fsz.cy);
                ok = false;
            } else {
                const size_t stride = (size_t)sz.cx * 4;
                const BufferDiff d = CompareBuffers(
                    static_cast<const uint8_t*>(full.BenchPixels()),
                    static_cast<const uint8_t*>(inc.BenchPixels()), stride * (size_t)sz.cy);
                if (d.differingBytes != 0) {
                    std::printf("FAIL  %s: frame %zu, %zu byte(s) differ, first at pixel "
                                "(%zu, %zu) channel %c\n",
                                name.c_str(), f, d.differingBytes,
                                (d.firstOffset % stride) / 4, d.firstOffset / stride,
                                "BGRA"[d.firstOffset % 4]);
                    // Both frames, in the golden format, for a closer look.
                    std::error_code ec;
                    std::filesystem::create_directories(dumpDir, ec);
                    const GoldenHeader h{ (uint32_t)sz.cx, (uint32_t)sz.cy, (uint32_t)stride };
                    for (auto [r, suffix] : { std::pair{ &inc, ".incremental.bgra" },
                                              std::pair{ &full, ".full.bgra" } }) {
                        std::vector<uint8_t> file = EncodeGoldenHeader(h);
                        const uint8_t* px = static_cast<const uint8_t*>(r->BenchPixels());
                        file.insert(file.end(), px, px + stride * (size_t)sz.cy);
                        WriteFileBytes(dumpDir / (name + suffix), file);
                    }
                    ok = false;
                }
            }
        }
        if (ok) ++matched; else ++failures;
        inc.Shutdown();
        full.Shutdown();
    }
    std::printf("%d of %zu configuration(s) match a full redraw on all %zu frames, "
                "before and after flipping the seconds\n",
                matched, GoldenCases().size(), 2 * timeline.size());
    if (failures) std::printf("%d FAILED\n", failures);
    return failures ? 1 : 0;
}

// ---- text format failure ------------------------------------------------------

// Makes every text format creation fail, then asks for a config reload and a
// DPI change that would both need new formats. Both must report the failure,
// and the next frame must be the one already on screen, not a crash or a
// blank panel. Once creation works again, a reload must apply.
int RunFormatFailureCheck(HWND hwnd) {
    int failures = 0, passed = 0;
    for (const Case& c : GoldenCases()) {
        const std::string name = GoldenName(c);
        Renderer r;
        if (!Setup(r, hwnd, c)) {
            std::printf("FAIL  %s: renderer init failed\n", name.c_str());
            ++failures;
            continue;
        }
        r.Render(kStart);
        const SIZE before = r.BenchSurface();
        const uint8_t* px = static_cast<const uint8_t*>(r.BenchPixels());
        if (!FrameComplete(r.BenchLastFrame()) || !px) {
            std::printf("FAIL  %s: first frame returned early\n", name.c_str());
            ++failures;
            r.Shutdown();
            continue;
        }
        const size_t bytes = (size_t)before.cx * 4 * (size_t)before.cy;
        const std::vector<uint8_t> expected(px, px + bytes);

        Case other = c;
        other.size = c.size == SizeClass::Large ? SizeClass::Small : SizeClass::Large;
        const UINT otherDpi = c.dpi == 96 ? 144 : 96;

        const char* error = nullptr;
        r.BenchFailTextFormats(true);
        if (r.SetConfig(MakeConfig(other)))  error = "SetConfig succeeded";
        else if (r.OnDpiChanged(otherDpi))   error = "OnDpiChanged succeeded";
        if (!error) {
            r.Render(kStart);
            const SIZE after = r.BenchSurface();
            px = static_cast<const uint8_t*>(r.BenchPixels());
            if (!FrameComplete(r.BenchLastFrame()) || !px)
                error = "frame after the failure returned early";
            else if (after.cx != before.cx || after.cy != before.cy)
                error = "surface size changed";
            else if (CompareBuffers(expected.data(), px, bytes).differingBytes != 0)
                error = "frame after the failure differs";
        }
        r.BenchFailTextFormats(false);
        if (!error) {
            if (!r.SetConfig(MakeConfig(other))) error = "SetConfig failed after recovery";
            else {
                r.Render(kStart);
                if (!FrameComplete(r.BenchLastFrame())) error = "frame after recovery returned early";
            }
        }

        if (error) {
            std::printf("FAIL  %s: %s\n", name.c_str(), error);
            ++failures;
        } else {
            ++passed;
        }
        r.Shutdown();
    }
    std::printf("%d of %zu configuration(s) keep their frame when text formats fail\n",
                passed, GoldenCases().size());
    if (failures) std::printf("%d FAILED\n", failures);
    return failures ? 1 : 0;
}

// ---- releasing the graphics while hidden (#85) --------------------------------

SIZE_T PrivateBytes() {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(),
                                 reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc)))
        return 0;
    return pmc.PrivateUsage;
}

struct HandleCounts {
    DWORD gdi = 0, user = 0, kernel = 0;
    // A count may drop as the system trims a cache; only growth is a leak.
    bool GrewFrom(const HandleCounts& o) const {
        return gdi > o.gdi || user > o.user || kernel > o.kernel;
    }
};

HandleCounts CurrentHandles() {
    HandleCounts h;
    h.gdi  = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    h.user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    GetProcessHandleCount(GetCurrentProcess(), &h.kernel);
    return h;
}

// Null when the frames match byte for byte, else what differs.
const char* CompareFrames(Renderer& got, Renderer& want) {
    if (!FrameComplete(got.BenchLastFrame()) || !FrameComplete(want.BenchLastFrame()))
        return "frame returned early";
    const SIZE a = got.BenchSurface(), b = want.BenchSurface();
    if (a.cx != b.cx || a.cy != b.cy) return "surface size differs";
    const uint8_t* pa = static_cast<const uint8_t*>(got.BenchPixels());
    const uint8_t* pb = static_cast<const uint8_t*>(want.BenchPixels());
    if (!pa || !pb) return "frame could not be read";
    const size_t bytes = (size_t)a.cx * 4 * (size_t)a.cy;
    return CompareBuffers(pa, pb, bytes).differingBytes ? "pixels differ" : nullptr;
}

// Releases the graphics as a long-hidden gadget does, changes the config and
// the DPI while they are gone, and resumes days later across a date change.
// Nothing may rebuild the device before the next Render, and the frames after
// it -- the rebuilt full one and the incremental one after it -- must match a
// renderer that never released anything. Repeated release cycles must not leak
// handles. Prints what the rebuild costs; --measure-release has the memory.
int RunReleaseCheck(HWND hwnd) {
    constexpr int kCycles = 20;
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);

    int failures = 0, passed = 0;
    std::vector<double> rebuildMs[2];   // by mode: digital, analog
    for (const Case& c : GoldenCases()) {
        const std::string name = GoldenName(c);
        Renderer r;
        if (!Setup(r, hwnd, c)) {
            std::printf("FAIL  %s: renderer init failed\n", name.c_str());
            ++failures;
            continue;
        }
        system_clock::time_point now = kStart;
        for (int i = 0; i < kWarmupFrames; ++i, now += seconds{ 1 }) r.Render(now);

        r.ReleaseGraphics();

        Case other = c;
        other.size = c.size == SizeClass::Large ? SizeClass::Small : SizeClass::Large;
        const UINT otherDpi = c.dpi == 96 ? 144 : 96;

        const char* error = nullptr;
        if (r.BenchHasDevice()) error = "device survived the release";
        else if (!r.SetConfig(MakeConfig(other)))   error = "SetConfig failed while released";
        else if (!r.OnDpiChanged(otherDpi))         error = "OnDpiChanged failed while released";
        else if (r.BenchHasDevice())                error = "a change while released rebuilt the device";

        Renderer ref;
        Case refCase = other;
        refCase.dpi = otherDpi;
        if (!error && !Setup(ref, hwnd, refCase)) error = "reference renderer init failed";

        // Three days on, so every city's date line is new as well.
        const system_clock::time_point resume = kStart + days{ 3 } + hours{ 1 };
        if (!error) {
            LARGE_INTEGER t0, t1;
            QueryPerformanceCounter(&t0);
            r.Render(resume);
            QueryPerformanceCounter(&t1);
            const int m = c.mode == DisplayMode::Analog ? 1 : 0;
            rebuildMs[m].push_back((double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart);

            ref.BenchForceFullRedraw();
            ref.Render(resume);
            error = CompareFrames(r, ref);
        }
        if (!error) {
            r.Render(resume + seconds{ 1 });   // an incremental frame on the rebuilt surface
            ref.BenchForceFullRedraw();
            ref.Render(resume + seconds{ 1 });
            if (const char* e = CompareFrames(r, ref)) error = e;
        }
        if (!error) {
            const HandleCounts start = CurrentHandles();
            system_clock::time_point t = resume + seconds{ 2 };
            for (int i = 0; i < kCycles && !error; ++i, t += seconds{ 1 }) {
                r.ReleaseGraphics();
                r.Render(t);
                if (!FrameComplete(r.BenchLastFrame())) error = "a rebuilt frame returned early";
            }
            const HandleCounts end = CurrentHandles();
            if (!error && end.GrewFrom(start)) {
                std::printf("      %s: GDI %lu -> %lu, USER %lu -> %lu, kernel %lu -> %lu\n",
                            name.c_str(), start.gdi, end.gdi, start.user, end.user,
                            start.kernel, end.kernel);
                error = "handles grew over the release cycles";
            }
        }

        if (error) {
            std::printf("FAIL  %s: %s\n", name.c_str(), error);
            ++failures;
        } else {
            ++passed;
        }
        ref.Shutdown();
        r.Shutdown();
    }

    for (int m = 0; m < 2; ++m) {
        if (rebuildMs[m].empty()) continue;
        std::printf("%-7s rebuild + first frame: median %5.1f ms, max %5.1f ms\n",
                    m ? "analog" : "digital",
                    Percentile(rebuildMs[m], 0.5), Percentile(rebuildMs[m], 1.0));
    }
    std::printf("%d of %zu configuration(s) rebuild the same frames after a release, "
                "with no handle growth over %d cycles\n",
                passed, GoldenCases().size(), kCycles);
    if (failures) std::printf("%d FAILED\n", failures);
    return failures ? 1 : 0;
}

// What one release frees, in a process that has drawn nothing else: a run of
// renderers in one process leaves the heap in a state that swamps the change.
// The config is #85's probe: horizontal, large, seconds on, 4 cities, DPI 192.
// Run it a few times and take the median.
int RunReleaseMeasure(HWND hwnd, DisplayMode mode) {
    const Case c{ mode, LayoutDir::Horizontal, true, SizeClass::Large, 192, 4, 24 };
    Renderer r;
    if (!Setup(r, hwnd, c)) {
        std::printf("renderer init failed\n");
        return 1;
    }
    system_clock::time_point now = kStart;
    for (int i = 0; i < kWarmupFrames; ++i, now += seconds{ 1 }) r.Render(now);

    const SIZE_T drawn = PrivateBytes();
    r.ReleaseGraphics();
    const SIZE_T released = PrivateBytes();

    LARGE_INTEGER freq, t0, t1;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    r.Render(now);
    QueryPerformanceCounter(&t1);
    const SIZE_T rebuilt = PrivateBytes();
    const bool ok = FrameComplete(r.BenchLastFrame());

    const SIZE sz = r.BenchSurface();
    std::printf("%s %ldx%ld: private %.0f KiB drawn, %.0f KiB released (-%.0f KiB), "
                "%.0f KiB rebuilt; rebuild + first frame %.1f ms%s\n",
                ModeName(mode), sz.cx, sz.cy, (double)drawn / 1024.0, (double)released / 1024.0,
                ((double)drawn - (double)released) / 1024.0, (double)rebuilt / 1024.0,
                (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart,
                ok ? "" : "  FRAME RETURNED EARLY");
    r.Shutdown();
    return ok ? 0 : 1;
}

// ---- trimming WARP after a full redraw (#89) -----------------------------------

// Private bytes 300 frames after the start, and 300 frames after a later full
// redraw (a date change, a reload), with the trim or, with `skipTrim`, as
// before #89. Compare the two in fresh processes, a few runs each: within one
// process each full redraw adds heap of its own that swamps the trim. #89's
// probe config for digital (vertical, medium, DPI 96), and its analog one
// (horizontal, large, DPI 144), where nothing is trimmed. Then the full
// redraw's time with and without the trim, alternating.
int RunTrimMeasure(HWND hwnd, DisplayMode mode, bool skipTrim) {
    const Case c = mode == DisplayMode::Analog
        ? Case{ mode, LayoutDir::Horizontal, true, SizeClass::Large, 144, 4, 24 }
        : Case{ mode, LayoutDir::Vertical, true, SizeClass::Medium, 96, 4, 24 };
    Renderer r;
    if (!Setup(r, hwnd, c)) {
        std::printf("renderer init failed\n");
        return 1;
    }
    r.BenchSkipTrim(skipTrim);
    system_clock::time_point now = kStart;
    for (int i = 0; i < 300; ++i, now += seconds{ 1 }) r.Render(now);
    const SIZE_T before = PrivateBytes();

    r.BenchForceFullRedraw();
    for (int i = 0; i < 300; ++i, now += seconds{ 1 }) r.Render(now);
    const SIZE_T after = PrivateBytes();
    const int trims = r.BenchTrims();
    bool ok = FrameComplete(r.BenchLastFrame());

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    std::vector<double> fullMs[2];   // without, with the trim
    for (int i = 0; i < 100; ++i, now += seconds{ 1 }) {
        const int t = i % 2;
        r.BenchSkipTrim(t == 0);
        r.BenchForceFullRedraw();
        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        r.Render(now);
        QueryPerformanceCounter(&t1);
        if (!FrameComplete(r.BenchLastFrame())) ok = false;
        fullMs[t].push_back((double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart);
    }

    const SIZE sz = r.BenchSurface();
    std::printf("%s %ldx%ld%s: private %.0f KiB after start, %.0f KiB after a full redraw, "
                "%d trim(s); full redraw median %.3f ms without, %.3f ms with%s\n",
                ModeName(mode), sz.cx, sz.cy, skipTrim ? " --skip-trim" : "",
                (double)before / 1024.0, (double)after / 1024.0, trims,
                Percentile(fullMs[0], 0.5), Percentile(fullMs[1], 0.5),
                ok ? "" : "  FRAME RETURNED EARLY");
    r.Shutdown();
    return ok ? 0 : 1;
}

// ---- the analog face cache without seconds (#103) -------------------------------

// Private bytes and the median render time of a minute-tick analog panel,
// without the face cache or, with `forceCache`, with it as before #103.
// #103's configs: horizontal, three cities, seconds off, medium at DPI 96 or
// large at DPI 192. Ten warm-up frames and fifty measured ones, a synthetic
// minute apart, as the gadget draws them. Compare the two in fresh processes,
// a few runs each, alternating.
int RunFaceCacheMeasure(HWND hwnd, SizeClass size, bool forceCache) {
    const Case c{ DisplayMode::Analog, LayoutDir::Horizontal, false, size,
                  size == SizeClass::Large ? 192u : 96u, 3, 24 };
    Renderer r;
    if (!Setup(r, hwnd, c)) {
        std::printf("renderer init failed\n");
        return 1;
    }
    r.BenchForceFaceCache(forceCache);
    system_clock::time_point now = kStart;
    for (int i = 0; i < 10; ++i, now += minutes{ 1 }) r.Render(now);

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    std::vector<double> ms;
    bool ok = true;
    for (int i = 0; i < 50; ++i, now += minutes{ 1 }) {
        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        r.Render(now);
        QueryPerformanceCounter(&t1);
        if (!FrameComplete(r.BenchLastFrame())) ok = false;
        ms.push_back((double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart);
    }
    const SIZE_T priv = PrivateBytes();

    const SIZE sz = r.BenchSurface();
    std::printf("analog nosec %s %udpi %ldx%ld%s: private %.0f KiB, render median %.3f ms%s\n",
                SizeName(size), c.dpi, sz.cx, sz.cy, forceCache ? " --force-cache" : "",
                (double)priv / 1024.0, Percentile(ms, 0.5),
                ok ? "" : "  FRAME RETURNED EARLY");
    r.Shutdown();
    return ok ? 0 : 1;
}

int Usage() {
    std::fprintf(stderr,
        "usage: WorldClockBench [--frames N]\n"
        "       WorldClockBench --write-golden [--golden-dir DIR]\n"
        "       WorldClockBench --check-golden [--golden-dir DIR]\n"
        "       WorldClockBench --check-incremental [--golden-dir DIR]\n"
        "       WorldClockBench --check-format-failure\n"
        "       WorldClockBench --check-release\n"
        "       WorldClockBench --measure-release digital|analog\n"
        "       WorldClockBench --measure-trim digital|analog [--skip-trim]\n"
        "       WorldClockBench --measure-face-cache medium|large [--force-cache]\n");
    return 2;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    int frames = 100;
    enum class Mode {
        Timing, WriteGolden, CheckGolden, CheckIncremental, CheckFormatFailure, CheckRelease,
        MeasureRelease, MeasureTrim, MeasureFaceCache
    } mode = Mode::Timing;
    std::filesystem::path goldenDir = L"golden";
    DisplayMode measureMode = DisplayMode::Digital;
    SizeClass measureSize = SizeClass::Medium;
    bool skipTrim = false;
    bool forceCache = false;

    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--frames" && i + 1 < argc) {
            frames = _wtoi(argv[++i]);
            if (frames < 1) return Usage();
        } else if (a == L"--golden-dir" && i + 1 < argc) {
            goldenDir = argv[++i];
        } else if (a == L"--write-golden") {
            mode = Mode::WriteGolden;
        } else if (a == L"--check-golden") {
            mode = Mode::CheckGolden;
        } else if (a == L"--check-incremental") {
            mode = Mode::CheckIncremental;
        } else if (a == L"--check-format-failure") {
            mode = Mode::CheckFormatFailure;
        } else if (a == L"--check-release") {
            mode = Mode::CheckRelease;
        } else if (a == L"--measure-release" && i + 1 < argc) {
            mode = Mode::MeasureRelease;
            const std::wstring m = argv[++i];
            if (m == L"analog")       measureMode = DisplayMode::Analog;
            else if (m != L"digital") return Usage();
        } else if (a == L"--measure-trim" && i + 1 < argc) {
            mode = Mode::MeasureTrim;
            const std::wstring m = argv[++i];
            if (m == L"analog")       measureMode = DisplayMode::Analog;
            else if (m != L"digital") return Usage();
        } else if (a == L"--skip-trim") {
            skipTrim = true;
        } else if (a == L"--measure-face-cache" && i + 1 < argc) {
            mode = Mode::MeasureFaceCache;
            const std::wstring s = argv[++i];
            if (s == L"large")       measureSize = SizeClass::Large;
            else if (s != L"medium") return Usage();
        } else if (a == L"--force-cache") {
            forceCache = true;
        } else {
            return Usage();
        }
    }

    // Same process setup as the gadget's wWinMain.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);   // for WIC

    HWND hwnd = CreateHiddenLayeredWindow();
    if (!hwnd) {
        std::fprintf(stderr, "could not create the layered window\n");
        return 1;
    }

    int rc = 0;
    switch (mode) {
        case Mode::Timing:      rc = RunTiming(hwnd, frames); break;
        case Mode::WriteGolden: rc = RunGoldens(hwnd, goldenDir, true); break;
        case Mode::CheckGolden: rc = RunGoldens(hwnd, goldenDir, false); break;
        case Mode::CheckIncremental: rc = RunIncrementalCheck(hwnd, goldenDir); break;
        case Mode::CheckFormatFailure: rc = RunFormatFailureCheck(hwnd); break;
        case Mode::CheckRelease: rc = RunReleaseCheck(hwnd); break;
        case Mode::MeasureRelease: rc = RunReleaseMeasure(hwnd, measureMode); break;
        case Mode::MeasureTrim: rc = RunTrimMeasure(hwnd, measureMode, skipTrim); break;
        case Mode::MeasureFaceCache: rc = RunFaceCacheMeasure(hwnd, measureSize, forceCache); break;
    }

    DestroyWindow(hwnd);
    CoUninitialize();
    return rc;
}
