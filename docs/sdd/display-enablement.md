# M10 monitor controls

On output layout v4, Settings → Displays adds an Enabled switch and lists
disabled connectors below the canvas. Tab to a switch or Enable button and
press Space to toggle it. One screen must stay active. Apply previews the
whole draft for 15 seconds. Keep confirms it and Escape reverts it.

The model retains the disabled monitor's mode, scale and rectangle. Only
active displays contribute to bounds, snapping, resize propagation, reset
and adjacency. Removing a bridge can split the desktop. In that case arrange
the remaining screens horizontally. Try the stored rectangle on enable,
then attach to the rightmost active display if necessary.

Selection follows identity across replacement snapshots. External changes
discard stale edits. The existing [M9 confirmation](display-modes.md) follows
the Settings window when the compositor evacuates a disabled output.

Run DisplayArrangement tests and settings_controls_acceptance under the
umbrella headless harness for keyboard handling and confirmation placement.
