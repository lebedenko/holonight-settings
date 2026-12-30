# Shortcut editing and recording

See the [shared M13 design](../../../docs/sdd/keyboard-shortcuts.md).
The page follows Keyboard and leaves navigation preferences there.
The coordinator owns the editor beyond the page lifetime. Application
discovery, native inspection and file watches start on the first visit.
Applications includes the built-in Open Terminal action. Its editor restores
defaults even when no terminal is installed. Only user-added applications
and commands offer removal.
Settings gives each page the space beside navigation. The initial size is
1244 × 800, bounded by the available screen. The normal minimum width is
924, with the existing compact Displays behavior. Embedded previews stay
with their owners. Long result text yields space to footer actions and the
full result is available on hover.

Search filters the cached action rows. No timer polls the compositor.
The window keeps category expansion across page visits. A query or filter
temporarily expands all matching categories. Modified includes explicit
overrides, Custom includes added applications and commands, and Conflicting
uses native assignment conflicts independently of availability messages.
The editor exposes native defaults separately from effective alternatives.
After command validation or application selection the editor signals the
action ID so the page can open its assignments, including for an existing app.

The list previews managed defaults and draft assignments even when management
is off. Personal bindings can differ. On HoloNight Desktop and labwc, saving
with management enabled replaces personal keybindings with native defaults
and assignments. Turning management off and saving restores personal bindings.

The list, alternative editor and recorder use HnKeyHint with literal text
and HnKeySequenceLabel for empty values.
Canonical XKB strings stay intact for editing, validation and dispatch. Display
capitalizes letters and expands common names such as Page_Up to Page Up.
Only the list abbreviates Ctrl + Alt + Shift as Meh and Super + Ctrl + Alt + Shift
as Hyper. Hover reveals the full modifiers even with management off. Search
accepts Meh+G and Hyper+T as well as their full forms. Accessible descriptions
and the editor always retain the individual modifiers.
Unknown names stay intact. Alternatives have separate groups and accessible names
use “plus” and “or”. Search matches both canonical and displayed combinations.

The shortcut sheets and external comparison share SettingsDialog for the
popup surface, title, padding and action row. Dialogs follow live scheme
changes both while open and when reopened after a switch.

The editor holds a baseline document, latest revision and independent draft.
A modified profile conflicts as one unit because approvals and alternative
ownership can span actions. Save after keyboard layout changes, inspect again,
stage through Config and invoke the Shell helper asynchronously. Keep edits
on error, restore conditionally and surface an external conflict if another
writer won. A direct session saves for a later managed login.

External Change Detected compares the baseline, latest valid file and draft
by stable action ID. External and pending values share a row when space
allows and stack in narrow windows. Show baseline exposes the original
values. Only changed fields appear. Groups use the earliest
available name and include IDs for duplicate names. Alternatives retain their
order. Missing built-in overrides use defaults, empty bindings are disabled
and absent custom actions are marked separately. Replacement approvals
identify the affected combination. A comment-only revision still requires a
decision and explains why the external settings match the baseline.

Changed commands show their status until Show commands reveals the three
quoted argument lists for that action in the visible columns. Closing or refreshing the comparison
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
capture, Escape and manual reassignment with the default and Fusion styles.
The same fixture checks all pages at both widths, category persistence,
filters, keyboard movement, application selection, command validation and
reset. Set HOLONIGHT_SHORTCUT_CAPTURES to an existing directory to save
rendered examples during a single controls test.
It stages competing edits in disposable configuration, checks both resolution
choices and cancellation, and verifies wrapped literal values, keyboard
scrolling, spoken alternatives, live colors and command concealment across
revisions. A failing test helper writes a newer profile during apply to
verify that conditional rollback preserves the competing edit.

## Shortcut filtering

The literal substring pass keeps its priority. The fallback uses shared
input-order filtering with adjacent swaps. Each binding is its own record,
so terms cannot combine keys from different shortcuts. Deduplicate by action
ID and keep the model's row order. Verify `shft sper`, `shfit spuer` and
`spuer+shfit` against `Super+Shift`.
