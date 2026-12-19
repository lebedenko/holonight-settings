# Editing the top bar

Bar owns order, fill and visibility controls. Weather owns provider setup,
location, units, refresh and presentation. Its visibility field keeps the
weather.show_in_bar key and belongs to Bar in Defaults and overrides.

ShellSettingsEditModel accepts permutations of the normalized shell order.
Dragging and keyboard moves reorder visible rows, leaving the labwc slot
in place on other compositors. A single fill value keeps the selection when
a section is switched off. Reset layout removes just the layout overrides.
DocumentEditSession serializes string lists as TOML aggregates so ordinary
preview, conflict resolution, Save and Discard also cover reordering.

The configuration document tests cover conflicts, reset, provider independence
and preservation of other preferences. Controls acceptance exercises keyboard
and pointer moves, visibility, fill choice and reset across compositor profiles.

The section and status lists share reorder controls. Each list owns its drag
target and emits a permutation of its own keys. Expansion belongs to the
section list so moving Statuses retains it. The nested list always includes
all nine widgets. Each switch has a separate document field, and Reset
statuses clears only the widget order and switches.
