// Whether anyone can see the gadget right now.
//
// With the display off, the session locked, or the session disconnected (a
// remote desktop client went away), every frame drawn is a frame nobody sees.
// The gadget pauses its tick while hidden and redraws the moment it is shown
// again, so the first visible frame is never stale.
//
// The three causes are tracked separately because they overlap: the display
// can go off while the session is locked, and turning it back on must not
// resume rendering behind the lock screen.
//
// The bookkeeping is pure so it can be unit tested without a session; the
// gadget feeds it WM_POWERBROADCAST / WM_WTSSESSION_CHANGE notifications.
#pragma once
#include <windows.h>
#include <optional>

struct Visibility {
    bool displayOff   = false;
    bool locked       = false;
    bool disconnected = false;
};

enum class VisibilityEvent {
    DisplayOff,
    DisplayOn,
    DisplayDimmed,       // still visible, just darker
    SessionLock,
    SessionUnlock,
    SessionDisconnect,
    SessionConnect,
};

enum class VisibilityTransition {
    None,     // still visible, or still hidden
    Hidden,   // was visible, now nobody can see it: stop the tick
    Shown,    // was hidden, now visible: redraw, then re-arm the tick
};

bool IsVisible(const Visibility& v);

// How long the gadget stays hidden before it releases the graphics it can
// rebuild: the device, the surface and the cached analog faces (#85). Rebuilding
// costs a few tens of milliseconds, so the delay is not about that cost; it
// keeps a quick lock-unlock or a display that blanks for a moment from tearing
// everything down and building it again.
constexpr UINT kReleaseGraphicsDelayMs = 60'000;

// Whether a release-timer WM_TIMER that arrives at `now` (GetTickCount64) is
// the one armed to fire at `deadline`. KillTimer does not take back a WM_TIMER
// already posted, so after an unlock and a quick re-lock the previous hidden
// interval's message can still arrive; it comes early for the new deadline
// and must not release anything. `kReleaseSlackMs` only absorbs the tick
// count's ~16 ms resolution, so a stale message is never taken as due more
// than a few ticks early. Should the real timer still read as early, nothing
// is lost: the timer is left armed and, being periodic, fires again one delay
// later.
constexpr ULONGLONG kReleaseSlackMs = 50;
bool ReleaseTimerDue(ULONGLONG now, ULONGLONG deadline);

// What the gadget does when visibility flips.
struct VisibilityActions {
    bool stopTick      = false;   // nobody sees the frames
    bool armRelease    = false;   // start the countdown to releasing the graphics
    bool cancelRelease = false;   // visible again before the countdown ran out
    bool redrawNow     = false;   // the last frame is from when it was hidden
};

VisibilityActions ActionsFor(VisibilityTransition t);

// A DPI change only re-lays out the panel while hidden; drawing it then would
// rebuild graphics that were released, for frames nobody sees. Becoming
// visible redraws at the new DPI anyway.
bool ShouldRenderOnDpiChange(const Visibility& v);

// Folds `e` into `v` and reports whether visibility flipped. A repeated
// notification, or one that changes a cause while another still hides the
// window, is None.
VisibilityTransition ApplyVisibilityEvent(Visibility& v, VisibilityEvent e);

// The event for a GUID_SESSION_DISPLAY_STATUS value: 0 off, 1 on, 2 dimmed.
// Anything else is nullopt -- an unknown state must not stop the clock.
std::optional<VisibilityEvent> DisplayStatusEvent(DWORD status);

// The event for a WM_WTSSESSION_CHANGE code, or nullopt for codes that do not
// change visibility (logon, logoff, remote control, ...).
std::optional<VisibilityEvent> SessionChangeEvent(WPARAM code);
