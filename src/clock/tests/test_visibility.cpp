// Tests for pausing the tick while nobody can see the gadget (Visibility.hpp).
#include "test_framework.hpp"
#include "Visibility.hpp"

namespace {

using E = VisibilityEvent;
using T = VisibilityTransition;

} // namespace

// ---- single causes --------------------------------------------------------

TEST(visibility_starts_visible) {
    CHECK(IsVisible(Visibility{}));
}

TEST(visibility_display_off_hides_and_on_shows) {
    Visibility v;
    CHECK(ApplyVisibilityEvent(v, E::DisplayOff) == T::Hidden);
    CHECK(!IsVisible(v));
    CHECK(ApplyVisibilityEvent(v, E::DisplayOn) == T::Shown);
    CHECK(IsVisible(v));
}

TEST(visibility_dimmed_keeps_rendering) {
    Visibility v;
    CHECK(ApplyVisibilityEvent(v, E::DisplayDimmed) == T::None);
    CHECK(IsVisible(v));
}

TEST(visibility_dimmed_after_off_shows) {
    // Off -> dimmed happens when input wakes the screen to the dimmed level.
    Visibility v;
    ApplyVisibilityEvent(v, E::DisplayOff);
    CHECK(ApplyVisibilityEvent(v, E::DisplayDimmed) == T::Shown);
}

TEST(visibility_lock_hides_and_unlock_shows) {
    Visibility v;
    CHECK(ApplyVisibilityEvent(v, E::SessionLock) == T::Hidden);
    CHECK(ApplyVisibilityEvent(v, E::SessionUnlock) == T::Shown);
}

TEST(visibility_disconnect_hides_and_connect_shows) {
    Visibility v;
    CHECK(ApplyVisibilityEvent(v, E::SessionDisconnect) == T::Hidden);
    CHECK(ApplyVisibilityEvent(v, E::SessionConnect) == T::Shown);
}

// ---- repeated notifications -----------------------------------------------

TEST(visibility_repeats_are_not_transitions) {
    // The current display state is also sent right after registering, so an
    // "on" while already on is routine.
    Visibility v;
    CHECK(ApplyVisibilityEvent(v, E::DisplayOn) == T::None);
    CHECK(ApplyVisibilityEvent(v, E::SessionUnlock) == T::None);
    ApplyVisibilityEvent(v, E::DisplayOff);
    CHECK(ApplyVisibilityEvent(v, E::DisplayOff) == T::None);
    ApplyVisibilityEvent(v, E::SessionLock);
    CHECK(ApplyVisibilityEvent(v, E::SessionLock) == T::None);
}

// ---- overlapping causes ---------------------------------------------------

TEST(visibility_display_on_behind_the_lock_screen_stays_hidden) {
    // Lock, the screen times out, then a key press lights it: the lock
    // screen is up, not the desktop.
    Visibility v;
    CHECK(ApplyVisibilityEvent(v, E::SessionLock) == T::Hidden);
    CHECK(ApplyVisibilityEvent(v, E::DisplayOff) == T::None);
    CHECK(ApplyVisibilityEvent(v, E::DisplayOn) == T::None);
    CHECK(!IsVisible(v));
    CHECK(ApplyVisibilityEvent(v, E::SessionUnlock) == T::Shown);
}

TEST(visibility_unlock_with_the_display_still_off_stays_hidden) {
    Visibility v;
    ApplyVisibilityEvent(v, E::DisplayOff);
    CHECK(ApplyVisibilityEvent(v, E::SessionLock) == T::None);
    CHECK(ApplyVisibilityEvent(v, E::SessionUnlock) == T::None);
    CHECK(ApplyVisibilityEvent(v, E::DisplayOn) == T::Shown);
}

TEST(visibility_remote_reconnect_to_a_locked_session_stays_hidden) {
    // An RDP client leaves a locked session; reconnecting lands on the lock
    // screen until the user signs in.
    Visibility v;
    ApplyVisibilityEvent(v, E::SessionLock);
    CHECK(ApplyVisibilityEvent(v, E::SessionDisconnect) == T::None);
    CHECK(ApplyVisibilityEvent(v, E::SessionConnect) == T::None);
    CHECK(ApplyVisibilityEvent(v, E::SessionUnlock) == T::Shown);
}

// ---- notification decoding ------------------------------------------------

TEST(visibility_display_status_values) {
    CHECK(DisplayStatusEvent(0) == E::DisplayOff);
    CHECK(DisplayStatusEvent(1) == E::DisplayOn);
    CHECK(DisplayStatusEvent(2) == E::DisplayDimmed);
}

TEST(visibility_unknown_display_status_is_ignored) {
    // Never stop the clock on a value we do not understand.
    CHECK(!DisplayStatusEvent(3).has_value());
    CHECK(!DisplayStatusEvent(0xFFFFFFFF).has_value());
}

TEST(visibility_session_change_codes) {
    CHECK(SessionChangeEvent(WTS_SESSION_LOCK) == E::SessionLock);
    CHECK(SessionChangeEvent(WTS_SESSION_UNLOCK) == E::SessionUnlock);
    CHECK(SessionChangeEvent(WTS_CONSOLE_DISCONNECT) == E::SessionDisconnect);
    CHECK(SessionChangeEvent(WTS_REMOTE_DISCONNECT) == E::SessionDisconnect);
    CHECK(SessionChangeEvent(WTS_CONSOLE_CONNECT) == E::SessionConnect);
    CHECK(SessionChangeEvent(WTS_REMOTE_CONNECT) == E::SessionConnect);
}

TEST(visibility_unrelated_session_codes_are_ignored) {
    CHECK(!SessionChangeEvent(WTS_SESSION_LOGON).has_value());
    CHECK(!SessionChangeEvent(WTS_SESSION_LOGOFF).has_value());
    CHECK(!SessionChangeEvent(WTS_SESSION_REMOTE_CONTROL).has_value());
}

// ---- releasing the graphics while hidden (#85) ------------------------------

TEST(visibility_hidden_stops_tick_and_arms_release) {
    const VisibilityActions a = ActionsFor(T::Hidden);
    CHECK(a.stopTick);
    CHECK(a.armRelease);
    CHECK(!a.cancelRelease);
    CHECK(!a.redrawNow);
}

TEST(visibility_shown_cancels_release_and_redraws) {
    const VisibilityActions a = ActionsFor(T::Shown);
    CHECK(a.cancelRelease);
    CHECK(a.redrawNow);
    CHECK(!a.stopTick);
    CHECK(!a.armRelease);
}

TEST(visibility_no_transition_does_nothing) {
    const VisibilityActions a = ActionsFor(T::None);
    CHECK(!a.stopTick);
    CHECK(!a.armRelease);
    CHECK(!a.cancelRelease);
    CHECK(!a.redrawNow);
}

TEST(visibility_display_cycling_while_locked_keeps_the_countdown) {
    // The screen goes dark and wakes to the lock screen: still hidden, so the
    // countdown started by the lock must neither restart nor be cancelled.
    Visibility v;
    CHECK(ActionsFor(ApplyVisibilityEvent(v, E::SessionLock)).armRelease);
    for (E e : { E::DisplayOff, E::DisplayOn, E::DisplayDimmed }) {
        const VisibilityActions a = ActionsFor(ApplyVisibilityEvent(v, e));
        CHECK(!a.armRelease);
        CHECK(!a.cancelRelease);
        CHECK(!a.redrawNow);
    }
}

TEST(visibility_lock_unlock_cycles_alternate_arm_and_cancel) {
    Visibility v;
    for (int i = 0; i < 3; ++i) {
        const VisibilityActions hide = ActionsFor(ApplyVisibilityEvent(v, E::SessionLock));
        CHECK(hide.armRelease && !hide.cancelRelease);
        const VisibilityActions show = ActionsFor(ApplyVisibilityEvent(v, E::SessionUnlock));
        CHECK(show.cancelRelease && show.redrawNow && !show.armRelease);
    }
}

TEST(visibility_unlock_behind_display_off_keeps_the_countdown) {
    // Unlocking remotely, or a scripted unlock, while the display stays off.
    Visibility v;
    ApplyVisibilityEvent(v, E::SessionLock);
    ApplyVisibilityEvent(v, E::DisplayOff);
    const VisibilityActions a = ActionsFor(ApplyVisibilityEvent(v, E::SessionUnlock));
    CHECK(!a.cancelRelease);
    CHECK(!a.redrawNow);
    CHECK(ActionsFor(ApplyVisibilityEvent(v, E::DisplayOn)).redrawNow);
}

TEST(visibility_dpi_change_renders_only_when_visible) {
    Visibility v;
    CHECK(ShouldRenderOnDpiChange(v));
    for (E hide : { E::DisplayOff, E::SessionLock, E::SessionDisconnect }) {
        Visibility h;
        ApplyVisibilityEvent(h, hide);
        CHECK(!ShouldRenderOnDpiChange(h));
    }
    ApplyVisibilityEvent(v, E::DisplayDimmed);
    CHECK(ShouldRenderOnDpiChange(v));   // dimmed is still visible
}

TEST(visibility_release_delay_outlasts_a_brief_lock) {
    // Long enough that a quick lock-unlock never rebuilds the device, and
    // within SetTimer's range.
    CHECK(kReleaseGraphicsDelayMs >= 10'000);
    CHECK(kReleaseGraphicsDelayMs <= USER_TIMER_MAXIMUM);
}

TEST(visibility_release_timer_fires_at_its_deadline) {
    const ULONGLONG deadline = 500'000;
    CHECK(ReleaseTimerDue(deadline, deadline));
    CHECK(ReleaseTimerDue(deadline + 30'000, deadline));   // delivered late
}

TEST(visibility_release_timer_tolerates_tick_resolution) {
    // GetTickCount64 advances in ~16 ms steps, so the real timer can read
    // slightly before its deadline.
    const ULONGLONG deadline = 500'000;
    CHECK(ReleaseTimerDue(deadline - 16, deadline));
    CHECK(ReleaseTimerDue(deadline - kReleaseSlackMs, deadline));
}

TEST(visibility_stale_release_timer_from_earlier_hide_is_ignored) {
    // Locked at t=0 (due at 60 s), unlocked at 59.99 s with the WM_TIMER
    // already posted, locked again at 60 s: the new deadline is 120 s, and the
    // old message handled at 60.01 s must not release anything.
    const ULONGLONG firstLock = 1'000'000;
    const ULONGLONG relock = firstLock + kReleaseGraphicsDelayMs;
    const ULONGLONG deadline = relock + kReleaseGraphicsDelayMs;
    CHECK(!ReleaseTimerDue(relock + 10, deadline));
    CHECK(!ReleaseTimerDue(deadline - kReleaseSlackMs - 1, deadline));
    // A stale message held up behind a busy UI thread until just short of the
    // new deadline is still early.
    CHECK(!ReleaseTimerDue(deadline - 500, deadline));
}

TEST(visibility_release_slack_covers_only_tick_resolution) {
    CHECK(kReleaseSlackMs >= 16);    // one GetTickCount64 step
    CHECK(kReleaseSlackMs <= 100);   // never a noticeable early release
}
