# Keyboard editor

SettingsSaveCoordinator owns a KeyboardLayoutEditModel. The editor exposes
the installed compositor capability on the Keyboard page. It loads the local
XKB registry on demand and searches descriptions, layout and variant names,
language codes and territories. Selection identity is the layout and variant
pair. Moving an entry moves its default designation with it.

Track baseline, draft and latest server snapshot separately. Clean editors
follow incoming changes. A dirty editor retains its draft until discard or
conflict resolution. Keep pending rebases onto the latest generation.
Save runs asynchronously after the other domains and keeps failed edits.

Exercise the fake backend tests and the keyboard branch of the controls
acceptance executable in stock and HoloNight sessions.
