# Shortcut editing and recording

See the [shared M13 design](../../../docs/sdd/keyboard-shortcuts.md).
The page follows Keyboard and leaves navigation preferences there.
The coordinator owns the editor beyond the page lifetime. Application
discovery, native inspection and file watches start on the first visit.
Applications includes the built-in Open Terminal action. Its editor restores
defaults even when no terminal is installed. Only user-added applications
and commands offer removal.
Search filters the cached action rows. No timer polls the compositor.

The list previews managed defaults and draft assignments even when management
is off. Personal bindings can differ. On HoloNight Desktop and labwc, saving
with management enabled replaces personal keybindings with native defaults
and assignments. Turning management off and saving restores personal bindings.

The list, alternative editor and recorder use literal HnKeySequenceLabel text.
Canonical XKB strings stay intact for editing, validation and dispatch. Display
capitalizes letters and expands common names such as Page_Up to Page Up.
Unknown names stay intact. Alternatives use a slash, and accessible names
use “plus” and “or”. Search matches both canonical and displayed combinations.

The editor and recorder bind dialog colors to the page palette so that
they follow scheme changes both while open and when reopened after a switch.

The editor holds a baseline document, latest revision and independent draft.
A modified profile conflicts as one unit because approvals and alternative
ownership can span actions. Save after keyboard layout changes, inspect again,
stage through Config and invoke the Shell helper asynchronously. Keep edits
on error, restore conditionally and surface an external conflict if another
writer won. A direct session saves for a later managed login.

External Change Detected compares the baseline, latest valid file and draft
by stable action ID. Only changed fields appear. Groups use the earliest
available name and include IDs for duplicate names. Alternatives retain their
order. Missing built-in overrides use defaults, empty bindings are disabled
and absent custom actions are marked separately. Replacement approvals
identify the affected combination. A comment-only revision still requires a
decision and explains why the external settings match the baseline.

Changed commands show their status until Show commands reveals the three
quoted argument lists for that action. Closing or refreshing the comparison
conceals them. Keep pending retains the whole draft for a later save.
Accept external adopts the whole file. Cancel leaves the conflict open
for later review.

Recording uses the unshifted US position of the native XKB scan code. Qt
key names are a fallback when a scan code is absent. The optional Wayland
client uses Qt GUI private surface access only when the private development
package and protocol are available. Recording owns the inhibitor until the
first combination, Escape, deactivation, manual entry or destruction.
The manual picker accepts canonical XKB names even when capture is intercepted.

ShortcutTest exercises the editor, event filter, rollback and external
updates. The controls acceptance executable opens the page, searches by
action and combination, checks visible and accessible labels, and exercises
capture, Escape and manual previews with the default and Fusion styles.
It stages competing edits in disposable configuration, checks both resolution
choices and cancellation, and verifies wrapped literal values, keyboard
scrolling, spoken alternatives, live colors and command concealment across
revisions. A failing test helper writes a newer profile during apply to
verify that conditional rollback preserves the competing edit.
