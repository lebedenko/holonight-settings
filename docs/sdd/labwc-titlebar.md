# Native labwc titlebar editing

The session context enables the Appearance section only on labwc.
SettingsSaveCoordinator owns LabwcTitlebarModel for the application lifetime.
The editor refreshes a clean draft on entry. Left and right lists drive both
the preview and the available choices. The appearance override switch, Save
for other domains, Reapply and Restore have no ownership of this field.

A dedicated asynchronous AppearanceAdapterClient probes protocol v1 for
`labwc-titlebar`. The get operation returns path, layout and editability.
Save completes the appearance attempt first, then sends the original path
and layout with the pending layout to the set operation. The adapter reads
the latest XML under its lock. Each domain reports its own result. A failed
write retains edits, while an unavailable reload after a write leaves a
clean draft with a warning.

A conflict supplies a new snapshot for the global review dialog. Accept
external replaces the draft. Keep pending advances its baseline and requires
another Save, which checks the target again. Discard reloads from disk.
No draft is persisted elsewhere.

Acceptance covers keyboard and pointer editing, navigation, both control
styles, compositor gating, combined saves, independent failures and conflict
choices. Native verification exercises the installed adapter with headless
labwc, including Shade and restart.
