# M9 display controls

Only the optional v3 capability exposes mode and percentage controls.
DisplayArrangementModel groups physical sizes by area and rates by exact mHz.
Resolution changes retain the rate if available, then prefer the advertised
default, then the highest rate. Preserve custom timings and external scale
until explicitly changed. Convert edited percentages to 120ths and truncate
transformed physical dimensions after float division as wlroots does.

Resize around the selected origin. Traverse shared edges breadth first in
snapshot order, keeping start, end, center or a clamped offset. Cycles may
produce conflicts. Keep the draft and require a connected non-overlapping
layout before submission. Reset moves displays without altering timings.

Keep drafts separate from document saves. Replace stale drafts on external
changes, retain selection by identity and present the compositor result.
The scrollable page fits reduced desktops and a compact modal window handles
previews that outgrow the main window. Escape reverts either confirmation.
Check synthetic mode lists, stacked and transformed outputs, fractional
sizes, cancellation and rendered Wayland scale changes in the umbrella smoke.
