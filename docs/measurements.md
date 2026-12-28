# Measurements

HANDOFF section 11, on the owner's PC unless it says otherwise. "Idle" counts
how often the process was scheduled again, with `test_wait 60` and
`test_loop 60`.

## M2, 2026-12-28

| | X (Xvfb) | Wayland (Sway) |
|---|---|---|
| Wake-ups in 60 seconds idle, waiting in `tt_wait()` | 0 | 0 |
| Wake-ups in 60 seconds idle, waiting in an own `poll()` loop | 0 | 0 |
