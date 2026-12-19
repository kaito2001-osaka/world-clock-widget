// Direct2D / DirectWrite renderer for the gadget panel.
//
// Rendering model: Direct2D draws, on a WARP (software) Direct3D 11 device we
// create ourselves, into a 32-bit premultiplied-alpha bitmap that is GDI
// compatible, and the frame is presented by handing that bitmap's GDI DC to
// UpdateLayeredWindow. This gives true per-pixel alpha (smooth rounded corners,
// clean anti-aliased text) plus an overall window opacity applied through the
// layered blend's constant alpha. On WARP the DC is a view of the bitmap's own
// memory, so there is a single pixel buffer and no per-frame copy.
//
// The device is ours, rather than the one Direct2D makes for a WIC bitmap
// render target, so that it can be created without WARP's worker threads: see
// CreateDevice.
//
// Frame cost: everything that depends only on the config, the DPI and the font
// is computed when one of those changes, not per frame -- including where each
// block sits (PanelLayout.hpp). A steady-state frame resolves each city's local
// time, repaints only each city's clock line or face (the bitmap still holds
// the rest of the previous frame), and presents only that area. An analog
// face's static part is cached per city, so such a frame blits it and draws
// only the hands. The whole
// panel is redrawn after a config, DPI or surface change, and when a date line
// changes.
#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <wrl/client.h>
#include <chrono>
#include <string>
#include <vector>

#include "Config.hpp"
#include "PanelLayout.hpp"
#include "TimeEngine.hpp"

class Renderer {
public:
    // Takes the config up front so the fonts are measured and the panel laid
    // out once, for the config that will actually be shown.
    bool Init(HWND hwnd, const Config& cfg);
    void Shutdown();

    // Both recompute the layout. They return false, and keep the previous
    // config / DPI, fonts and layout, when the fonts could not be recreated.
    bool SetConfig(const Config& cfg);
    bool OnDpiChanged(UINT dpi);        // dpi = pixels per 96

    // Pixel size the window should be to fit the current config at this DPI.
    SIZE DesiredClientSize() const { return desired_; }

    // Render the current frame and present it via UpdateLayeredWindow.
    // Resizes the layered surface (and window) to DesiredClientSize().
    void Render(std::chrono::system_clock::time_point now);

    // Drop everything Render can rebuild on its own: the device, the surface,
    // the brushes and the cached analog faces. For long stretches nobody can
    // see the panel (#85). The fonts and the layout stay, since they cost
    // DirectWrite measuring rather than memory; the next Render creates a new
    // device and redraws the whole panel.
    void ReleaseGraphics() { ReleaseDevice(); }

#ifdef WORLDCLOCK_BENCH
    // Instrumentation for WorldClockBench only; the product exe is compiled
    // without it, so neither its code nor this class's layout changes.
    // QPC stamps taken through the last Render(): start, after UpdateFrame,
    // before BeginDraw, once the drawing is rasterized and the target's DC
    // obtained, a second stamp there (where a full-surface CopyPixels used to
    // end), after the present (UpdateLayeredWindow, ReleaseDC and EndDraw).
    // A frame that returned early leaves the later stamps at zero.
    struct BenchStamps { LONGLONG t[6]; };
    const BenchStamps& BenchLastFrame() const { return bench_; }
    // The last frame as UpdateLayeredWindow reads it, through the target's
    // DC, as top-down rows of width * 4 bytes. Null if it could not be read.
    // Read on demand, so the timed frames do not pay for it.
    const void* BenchPixels();
    SIZE BenchSurface() const { return surface_; }
    // Make the next Render() redraw the whole panel, as the first frame does;
    // the reference that incremental frames are compared against.
    void BenchForceFullRedraw() { fullRedraw_ = true; }
    // While set, every text format creation fails, as on out of memory.
    void BenchFailTextFormats(bool fail) { benchFailTextFormats_ = fail; }
    // Whether a device exists, so a check can tell that nothing rebuilt it.
    bool BenchHasDevice() const { return rt_ != nullptr; }
    // While set, full redraws skip the WARP trim, as before #89, so a
    // measurement can compare the two.
    void BenchSkipTrim(bool skip) { benchSkipTrim_ = skip; }
    // Trims done since the renderer was created.
    int BenchTrims() const { return benchTrims_; }
    // While set, analog faces are cached with seconds hidden too, as before
    // #103, so a measurement can compare the two in one binary.
    void BenchForceFaceCache(bool force) { benchForceFaceCache_ = force; }
#endif

private:
#ifdef WORLDCLOCK_BENCH
    bool benchSkipTrim_ = false;
    bool benchForceFaceCache_ = false;
    int  benchTrims_ = 0;
    bool benchFailTextFormats_ = false;
    BenchStamps bench_{};
    std::vector<unsigned char> benchPixels_;
#endif
    Microsoft::WRL::ComPtr<ID2D1Factory1>      d2dFactory_;
    Microsoft::WRL::ComPtr<IDWriteFactory>     dwFactory_;
    // The device context on our WARP device, and its GDI view. They hold the
    // device; the brushes belong to it too, so they outlive a resize.
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> rt_;
    Microsoft::WRL::ComPtr<ID2D1GdiInteropRenderTarget> gdi_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1>       target_;   // GDI-compatible, per-size
    // The same WARP device, kept only to Trim() it (#89). Null if the device
    // does not offer it; the panel then draws the same, just without trimming.
    Microsoft::WRL::ComPtr<IDXGIDevice3>       dxgi_;

    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmtLabel_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmtTime_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmtDate_;

    // Fixed colours, so they live as long as the device rather than being
    // created eleven times a frame.
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brBg_, brLabel_, brTime_, brDate_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brAmFace_, brAmHand_, brAmTick_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brPmFace_, brPmHand_, brPmTick_;

    // Per-city state that only changes with the config, the DPI, or the drawn
    // string. Labels never change between reloads, dates change once a day,
    // and only the clock line is rebuilt every frame.
    struct CityVisual {
        std::wstring label;                  // UTF-16, converted once
        D2D1_SIZE_F  labelSize = { 0.f, 0.f };
        Microsoft::WRL::ComPtr<IDWriteTextLayout> labelLayout;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> dateLayout;
        // The day dateLayout was formatted from. Comparing fields rather than
        // formatted strings keeps the steady-state frame allocation-free.
        LocalTimeFields dateFields;
        // Whether the label's / date's ink reaches into the city's dirty rect,
        // and so has to be redrawn inside it on a steady-state frame.
        bool labelInDirty = true;
        bool dateInDirty = true;
        // Analog only: the city's dirty rect as a steady-state frame paints it
        // before the hands -- background, face, rim and ticks -- copied out of
        // the target, so a later frame blits it back instead of rasterizing
        // them again. Sized to the dirty rect, so dropped on any layout change
        // (and with the device); refilled, not reallocated, when the palette
        // flips at noon and midnight. Only kept with seconds shown
        // (CachesAnalogFaces); a minute-tick panel draws the face each time.
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> faceCache;
        bool faceCached = false;      // faceCache holds this layout's face
        bool faceCacheAm = false;     // in the AM palette (UsesAmPalette)
    };
    std::vector<CityVisual>      visuals_;
    std::vector<D2D1_SIZE_F>     sizes_;   // block size per city (config-level)
    std::vector<ZoneClock>       clocks_;  // per city, caches its UTC offset
    std::vector<LocalTimeFields> lts_;     // per frame, reused between frames

    // Scaled lengths the draw calls use, derived from the DPI and the size
    // class in RecomputeLayout rather than re-derived every frame.
    struct Metrics {
        float pad = 0.f, lineGap = 0.f, cityGap = 0.f, corner = 0.f;
        float faceD = 0.f, tickStroke = 0.f, hub = 0.f;
        float hourHand = 0.f, minuteHand = 0.f, secondHand = 0.f;
    };
    Metrics m_;
    std::vector<CityGeometry> geom_;       // block positions + dirty rects
    RECT         dirtyUnion_ = { 0, 0, 0, 0 };   // what a steady frame presents
    // The next frame repaints and presents the whole panel rather than only
    // the dirty rects: nothing valid is in the bitmap yet, or something outside
    // the dirty rects (layout, a date line) has changed.
    bool         fullRedraw_ = true;
    // Trim WARP after each full redraw: the steady frames of this layout draw
    // no anti-aliased geometry (SteadyFramesDrawNoGeometry), so the memory the
    // rounded background took is idle until the next full redraw.
    bool         trimAfterFull_ = false;
    float        maxW_ = 0.f;              // widest block, for vertical layout
    std::wstring dateFormatW_;             // UTF-16 date pattern, converted once

    HWND    hwnd_   = nullptr;
    SIZE    surface_ = { 0, 0 };   // current target size

    UINT    dpi_ = 96;
    Config  cfg_;
    SIZE    desired_ = { 240, 200 };
    // Widest digit glyph in the current font; measuring against it keeps the
    // panel from resizing every second as the digits change.
    wchar_t widestDigit_ = L'0';
    // Largest a time / date line could ever be with this config, DPI and font.
    // Sizing blocks from these rather than from the live string is what stops
    // the panel jumping at the 9 -> 10 hour and day rollovers.
    D2D1_SIZE_F worstTime_ = { 0.f, 0.f };
    D2D1_SIZE_F worstDate_ = { 0.f, 0.f };

    bool CreateDevice();            // device, context and brushes
    void ReleaseDevice();           // all of the above, and the target
    bool EnsureSurface(int w, int h);
    bool CreateDeviceResources();   // brushes, tied to the device
    void ReleaseDeviceResources();
    // UpdateLayeredWindowIndirect from `frame`, the target's DC.
    bool Present(HDC frame, SIZE size, bool full);
    // False, with the current formats kept, when a font could not be created.
    bool CreateTextFormats();
    void RecomputeWorstCaseSizes();
    void RecomputeLayout();         // m_, block sizes, maxW_, desired_, clocks_, geom_
    void RebuildVisuals();          // labels + cached layouts, after a change
    void UpdateFrame(std::chrono::system_clock::time_point now);
    float Sc(float logical) const;  // logical px -> device px

    // Content size (DIP) of one city block in the current mode (digital text
    // stack, or analog face + date + label). Worst-case, so it does not change
    // as the clock ticks.
    D2D1_SIZE_F MeasureBlock(size_t index) const;

    // Width a block occupies in the current layout: its own in horizontal,
    // the shared widest in vertical (so left edges line up).
    float BlockWidth(size_t index) const;

    // The rounded panel background, over a transparent clear. Both respect an
    // axis-aligned clip, so this also restores the background under one city.
    void DrawBackground(ID2D1RenderTarget* rt);
    // One city: label, clock line or face, date. With `dirtyOnly`, the label
    // and date are skipped unless their ink reaches the city's dirty rect --
    // the caller has clipped to that rect, so they could not change a pixel.
    void DrawCity(ID2D1RenderTarget* rt, size_t index, bool dirtyOnly);
    void DrawCityDigital(ID2D1RenderTarget* rt, size_t index, bool dirtyOnly);
    // Analog faces switch between an AM (light) and PM (dark) palette per city
    // based on that city's local hour; the accent brush draws the name and the
    // second hand.
    void DrawCityAnalog(ID2D1RenderTarget* rt, size_t index, bool dirtyOnly);
    // The two halves of DrawCityAnalog, in its order: the face that only
    // changes with the palette (fill, rim, ticks), then the hands, the hub
    // and the text over it.
    void DrawAnalogFace(ID2D1RenderTarget* rt, size_t index, bool am);
    void DrawAnalogHands(ID2D1RenderTarget* rt, size_t index, bool am, bool dirtyOnly);
    // Copy the city's dirty rect, as just drawn, into its face cache. Call
    // with no clip pushed. Leaves the cache marked empty if it fails.
    void RefreshFaceCache(size_t index, bool am);
};
