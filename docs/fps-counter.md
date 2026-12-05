# Frame-rate overlay

The desktop shell shows a small frame-rate pill in the bottom-right corner, in
the same place BlueStacks puts its counter. It is an overlay, not a settings
page: it must be readable during play and must never cover the controls the user
is trying to press.

## What the number means

`FpsMeter` (`graphics/include/veldroid/graphics/fps_meter.hpp`) measures frames
that were actually presented. It keeps the timestamps inside a rolling window
(one second by default) and reports:

```
fps = (frames_in_window - 1) * 1000 / (newest_ms - oldest_ms)
```

At least two frames with distinct timestamps are required. The `total_frames`
counter tracks the whole session, but the displayed rate only uses the window.

The overlay refreshes twice per second so the number is readable instead of
flickering on every frame.

## Honesty rules

- Before the graphics bridge reports a frame, the overlay reads `FPS --`, not
  `0` and not a target value.
- A stalled stream becomes unmeasured when its frames leave the window.
- Out-of-order or backwards timestamps are dropped rather than producing a
  negative frame time.
- If the emulator presents frames at 30 FPS, the overlay shows 30 even when the
  configured target is 60. It reports measurement, not intent.
- The Performance page's "Frame time" tile stays "Not measured" because frame
  time distribution and 1% lows are not collected yet.

No component calls `AppController::recordFrame()` yet. That is deliberate: there
is no render surface, so there is no frame to count. Wiring the graphics bridge
or the guest status channel to this method is the remaining work.

## Data path

```
renderer presents a frame
        |
        v
AppController::recordFrame()
        |
        v
FpsMeter (rolling 1 s window)
        |
        v  every 500 ms
FpsOverlay  "FPS 60"  or  "FPS --"
```

`QML` binds to `App.fpsMeasured`, `App.fps` and `App.fpsLabel`. The overlay in
`apps/desktop/qml/components/FpsOverlay.qml` is placed by `Main.qml` at the
bottom-right of the window.

## Limits

- Host-side only. Guest frame times, renderer queue depth and 1% lows are not
  measured.
- The overlay is not clickable and does not pause or hide while the setup wizard
  is open; the wizard is modal, so it draws above the overlay.
- The Qt desktop build is optional (`VELDROID_BUILD_DESKTOP=OFF`), so CI does not
  compile or render the QML. The meter itself is tested on every platform.

## Tests

`tests/test_fps_meter.cpp` covers startup, one-frame and equal-timestamp
unmeasured states, steady rates, window sliding, stalled streams, backwards
timestamps, custom windows, the zero-window guard and reset.
