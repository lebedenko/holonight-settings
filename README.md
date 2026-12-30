# HoloNight Settings

For current build, test, container acceptance and provider workflows, see [DEVELOPMENT.md](DEVELOPMENT.md).

The standalone Qt 6 settings application edits shared appearance and Shell preferences. Shell owns its exported
configuration schema; the toolkit-neutral Config library owns document editing and appearance compatibility.
Each other application retains its own configuration and settings UI.

In **Shortcuts**, search and filter even with management off. Enable management
to edit a combination, double-click an action or use Enter. The row menu
(Menu or Shift+F10) offers clearing, restoring defaults and removing custom
actions. **Add shortcut** opens application and command choices. Changes stay
in the draft until Save. On HoloNight Desktop and labwc, saving with management
on replaces personal keybindings. Turn it off and save to restore them.

Search ignores case and shows substring matches within the selected filter first.
If none match, you can omit letters and enter words in any order. For example,
`shft sper` and `sper+shft` both find `Super+Shift+Tab`. You can combine an action
name with its keys. A failed word of four to 64 characters can also recover one
adjacent letter swap, so `shfit spuer` finds the same shortcut. Keys from separate shortcuts for the same action must match
one combination at a time.

The list shortens **Ctrl + Alt + Shift** to **Meh** and **Super + Ctrl + Alt + Shift**
to **Hyper**. Hover over either keycap to see the modifiers. Search accepts both
forms, such as `Meh+G` and `Ctrl+Alt+Shift+G`. The editor shows the full combination.

See [Shortcuts](docs/sdd/keyboard-shortcuts.md) for recording and conflict handling.

## Notifications

Open **Notifications** in Settings or use the gear on the sidebar’s Notifications tab.
Applications appear as Shell receives their notifications. Use the switch to enable
an application and choose which urgency levels to block. Critical notifications
always pass through. Changes apply immediately. If another daemon owns notifications,
the page identifies it. Settings reconnects when Shell restarts.

## Audio

Use Devices for default input and output, mute, volume and signal tests. Applications shows the actual
endpoints for active streams and can move current streams to the defaults. Diagnostics shows profiles,
port availability and mixer evidence. Preview a JSON report before saving. A microphone test runs only
on request. Profile changes and hardware switch repairs require confirmation.

## Build

Qt >=6.11 (Core, Gui, Quick, QML, D-Bus, XML), GIO (gio-unix-2.0), shared-mime-info, CMake 3.25+, Ninja, libxkbcommon, xkbregistry, libpulse, libasound, libpipewire-0.3, libsecret and toml++ are required.
Install Python 3 and GTest >=1.14 CONFIG with GMock for verification. Prepare the sibling Config,
System Services (with Audio), Qt (with Wayland), Search and Shell standalone configuration and calendar client packages explicitly.

See [DEVELOPMENT.md](DEVELOPMENT.md) for current native and container commands.

Appearance persistence is provided by `HoloNight::Config`, while Shell product settings use
`HoloNightShellConfig::Config`. Settings owns only edit state and user-facing save coordination.

## Quick Controls style and discovery

Standard application controls use `import QtQuick.Controls as Controls`. Explicit `Holonight.Core` and
`Holonight.Controls` imports retain the shared design system. Run `task qml-import-check` to check this policy.
The executable embeds `:/qtquickcontrols2.conf` with `Style=Holonight`. Qt supports an environment override
(`QT_QUICK_CONTROLS_STYLE=Fusion`), `-style Fusion`, or an external `QT_QUICK_CONTROLS_CONF` file; there is no
imperative style selection.

See [DEVELOPMENT.md](DEVELOPMENT.md) for current native and container commands.

For isolated acceptance, configure with `BUILD_TESTS=ON`, a staged `CMAKE_PREFIX_PATH`, and a disposable
`CMAKE_INSTALL_PREFIX`. CTest runs the real window under HoloNight/Fusion and actual build launches in four
style-selection modes using private D-Bus sessions and temporary configuration. After installing settings and
its dependencies into the configured prefix, run `tests/check_settings_startup.py` against its `bin/holonight-settings`
and `lib/qt6/qml` in `default`, `environment`, `command-line`, and `configuration` modes.
Install at the configure-time prefix: the D-Bus activation service records that exact executable path.
See the [UQC-103 verification record](docs/sdd/unified-qtquick-controls/IMPLEMENTATION.md).

## Calendar

Choose Monday (default) or Sunday as the first weekday. Use **Add calendar** to
test an HTTPS or webcal subscription, or connect a CalDAV account over HTTPS.
Choose at least one discovered calendar. If discovery is unavailable, Advanced
accepts exact names, one per line. A blank include list means all calendars,
then exclusions apply.

Select the color dot beside a subscription or a calendar inside an expanded
CalDAV account. Choose a preset, enter #RRGGBB, or reset to automatic to use
the remote color or an assigned palette color. Save or discard as usual.

Use the account menu to edit, sync or remove a source. **Done** stages an edit.
**Save** writes changes and stores subscription URLs and new passwords in the system keyring.
Leave the subscription URL blank to keep or retest it. Existing plaintext
entries stay unchanged until you replace the URL or remove and re-add the subscription.
Leave the password blank to keep it on the same server. Changing the server
origin requires a new password. **Discard Changes** reloads saved accounts.
Removing a source leaves the remote events intact. When Shell is stopped,
editing remains available and sync status and actions are unavailable.

## Configuration editing

Save writes pending value patches and retains unrelated text, comments and unknown fields. Reset removes the selected
override; absent values use domain defaults. Valid appearance v1 files upgrade to sparse v2 on their first successful
save while retaining other explicit values. Unsupported versions and invalid external documents cannot be overwritten.

External changes update untouched controls. Pending edits remain visible; review conflicts per preference and either
keep the pending value or accept the external value. Save checks the latest disk values again. Discard loads the latest
valid document; a failed reload retains edits. Defaults and override status, sparse resets and diagnostics appear on
the existing Appearance, Bar and Weather pages. API key conflict values are masked.

Appearance and Shell saves report separate outcomes. Appearance is staged before native application; failures restore
the exact prior document only while both its staged revision and physical target remain current. An intervening editor
change is preserved and reported as an application failure. Cooperating writers lock the target's sibling lock file;
arbitrary editors retain a race between the final revision check and replacement. No daemon or running Shell is needed
for document editing. Files, Viewer and other applications are outside this settings migration.

In a labwc session, **Appearance → Window titlebar** previews the buttons on
server-decorated windows. Drag buttons between rows or within a row. Use Tab
and Space to open a button’s move, transfer or remove menu. Delete removes
the focused button. The plus menu offers unused buttons, including Roll Up/Down.
Both sides may be empty. Save writes the personal labwc configuration and
requests a reload. Discard Changes reads the file again. For a packaged or
system file, copy the displayed file to `$XDG_CONFIG_HOME/labwc/rc.xml`
(normally `~/.config/labwc/rc.xml`) and log in again. The editor requires
the [native titlebar capability](docs/sdd/labwc-titlebar.md).

In **Bar → Sections**, drag a handle or use the up and down buttons. You can
move disabled sections. Pick **Fill width** for Active window, Taskbar (labwc)
or Spacer. Spacer takes over while the selected section is unavailable.
**Reset layout** restores order, visibility and fill preferences. Use **Save**
to apply the layout on every monitor or **Discard** to abandon pending changes.

Expand **Statuses** to reorder or hide individual widgets, even when the
section is disabled or a device is disconnected. **Reset statuses** restores
the nine widget switches and their order. **Reset layout** leaves them intact.

Weather appears by default once data is available. Turn it off under **Bar**
to hide it without changing the provider. **Configure weather** opens the
Weather page. Switching providers preserves the bar preference.

Weather settings initially show only “Choose a provider…” when no provider or nonempty
legacy weather API key is saved. A saved provider remains selected even if setup is
incomplete; legacy API keys select OpenWeatherMap. Selecting a provider immediately
reveals its settings and stages the choice through Save/Discard. First selection
uses manual location unless a location source override exists. Existing units,
display preferences, credentials and location values are preserved when switching
providers. OpenWeatherMap shows its API key field; automatic location shows the
IP geolocation credentials.

## Profile

Open **Profile** to see your display name, read-only username, and avatar.
Activate the avatar to choose an installed image or use **Open Files…** to
browse for a local PNG or JPEG. Review the preview and select **Save Avatar**
to apply it. If the save fails, the preview stays visible so you can retry.
Select **Display Name** to edit it. Clearing the display name restores username
display where applications use it as a fallback.

Under **Account**, select **Password** for the signed-in local account.
Follow the prompts from the system password tool. Your system’s password
policy determines which passwords it accepts. Profile settings are available
when AccountsService can load your account.

## File Types & Default Apps

The page opens with common formats. Search by extension, MIME name, description or application,
or switch to All types or My changes. Select a row to choose the default app. Manage apps adds
or removes applications from the list. Edit type changes the description, icon and filename
patterns. Separate patterns with spaces, for example `*.note *.notes`. Show detection rules
displays the content detection rules from installed MIME packages.
Use Test a file to preview the pending definition and default app. The preview uses `gio` and
`update-mime-database` in a temporary directory when definitions have changed.

Save writes current-user definitions to `$XDG_DATA_HOME/mime/packages/holonight-settings.xml`
and app choices to `$XDG_CONFIG_HOME/mimeapps.list`. Reset file type removes the Settings
override. Reset apps clears the user's associations for that type. Discard Changes reloads both.
If another program changes either file, discard and reopen the editor before retrying.

## Trash retention

The **Trash** page controls automatic deletion, which starts disabled. Choose
a retention period from 1 through 365 days and opt in any NFS exports you want
included. Save and Discard use the application footer. See the
[Trash settings guide](docs/sdd/trash/README.md).

## Wallpaper picker

Run `holonight-settings --wallpaper` to open the dedicated Wallpaper window.
The **Change Wallpaper** launcher, the wallpaper thumbnail in Appearance, and
the shell desktop menu open the same picker. Settings and Wallpaper share one
process and close independently.

Choose a collection or folder. Hover over a thumbnail to see its name, or use
the arrow keys and press Enter to select it. Thumbnails fill their frames.
The preview shows the complete image, its dimensions and file size. Use the
heart beside the title to add or remove a favorite.

Choose a **Display** and press **Apply** to save by connector name. The first
individual Apply captures the wallpapers currently shown on connected displays.
Check them before applying if the screen order has changed. Disconnecting a display
preserves its wallpaper and pending choices. If the target disappears, select a
display again. **Apply to all displays** replaces every assignment, including
disconnected displays, with one shared image. **Close** discards unapplied assignments.
Added folders and
favorites persist in `$XDG_CONFIG_HOME/holonight/settings-wallpapers.ini`.

The **HoloNight** entry combines images from `/usr/share/backgrounds/holonight/`
and `/usr/local/share/backgrounds/holonight/`. The umbrella installer places
the collection in the first directory. Administrators can add images to the second.
The picker scans both directory trees and updates while open. The entry remains
visible when both directories are missing or empty.

Existing XDG data directories under `wallpapers/holonight` appear individually
as **HoloNight (legacy)**. These entries, **Pictures**, and folders you add scan
only the top level. Add a subfolder explicitly to browse its images.
**All Wallpapers** combines every source and shows each canonical image path
once. **Favorites** shows the images you marked with a heart.

See [the feature record](docs/sdd/dedicated-wallpaper-picker.md) for activation,
conflict resolution, and display assignment behavior.

See [DEVELOPMENT.md](DEVELOPMENT.md) for current native and container commands.

Settings detects the session compositor once at startup using the installed System Services
selector. The Bar page shows **Visible workspace count** on Hyprland, Sway and labwc;
it limits the number of workspace labels shown in the bar. Taskbar, grouping, window
overview and desktop-menu controls appear only on labwc. Unknown or ambiguous sessions
show common controls only. Defaults and overrides follows the same filtering.

All sessions share the existing configuration file and schema. Hidden settings retain
their saved values and are preserved when saving other settings. Temporary compositor
IPC failures do not change which controls are available.

## Finding a page

Type part of a page name in **Search settings**. Use the up and down arrows to
choose a match, Enter to open it and Escape to clear the filter. Filtering leaves
the current page open.

## Bluetooth

Bluetooth changes take effect immediately. The footer remains available on this
page while other settings have pending edits, a save in progress or conflicts.

Choose an adapter if more than one is available. Use the gear beside the power
switch to rename the computer or make it visible for three minutes. **Add Device**
starts discovery and takes you to **Available Devices**. Put the device in
pairing mode, choose **Pair** and follow any prompts. After successful pairing,
Settings tries to trust and connect the device. You can stop scanning at any time.

**My Devices** shows connected devices first. Select a device to connect or
disconnect it, edit or reset its name with the pencil, change trust or blocking,
or confirm removal with **Forget Device**. **General** shows the type and address,
**Services** lists reported services and **Advanced** shows technical details
including UUIDs and signal strength.

Settings uses BlueZ through installed `HoloNightSystem::Bluetooth`, works without shell,
and owns its pairing dialog. Scanning stops when the page/window is hidden, and
leaving cancels pairing. The application
never powers adapters at startup or changes rfkill, host services, or Blueman.

## Keyboard layouts

In HoloNight Desktop, open **Settings → Keyboard** and select **Add layout**.
Search by language, country or variant. Add up to four distinct entries and use
the arrows to set the switching order. Choose the default separately. Removing
the default selects the first remaining entry. Save applies changes immediately.

Super+Space cycles the layouts by default. You can also choose Alt+Shift,
Ctrl+Shift or both Shift keys. The shortcut is inactive with one entry.

**Global** shares the current layout. **Per application** remembers it across
windows and application restarts until logout. **Per window** forgets it when
the window closes. Changing mode keeps the current selection for the focused
context. The default applies at login and to new contexts.

The compositor uses the session XKB settings until the first keyboard layout
save. It stores preferences in `$XDG_CONFIG_HOME/holonight/keyboard.ini`.
Other sessions retain their own layout controls. Building Settings requires
the `xkbregistry` pkg-config module and the System Services Compositor component.

## Navigation style

Choose **Settings → Keyboard → Navigation style** to use Standard (the default) or
Vim navigation in Files, the standalone file chooser, and the Bluetooth popup. The preference
applies live, independently of Shell; text editing remains conventional. Standard
keeps arrow, Home/End, Page Up/Down and Tab navigation. Vim adds h/j/k/l, gg/G,
counts, Ctrl+U/D half pages and Ctrl+H/J/K/L panel focus where supported. In file
lists h/l go to parent/open; in grids they move horizontally. `.` toggles hidden
files; Alt+D edits the location. Text fields and modal dialogs isolate navigation.

The shared preference is in `$XDG_CONFIG_HOME/holonight/config.toml`, or
`~/.config/holonight/config.toml` when XDG_CONFIG_HOME is unset:

```toml
[input]
navigation = "vim-navigation"
```

Use `navigation = "standard"` or remove the key to restore Standard. Missing files
are never created by readers. Valid replacement/deletion applies live; invalid
updates retain the last valid setting and expose reader diagnostics. Settings Save,
Discard, reset and conflict resolution apply to this preference. Edits preserve
Shell sections, comments and unknown keys; appearance stays in its own document.

For manual migration from the unreleased `input.toml` contract, copy its `profile`
value into `[input].navigation` in `config.toml`. The old `version` and `profile`
keys are no longer read. Old files are never deleted automatically. There are no
application-specific navigation overrides.

Save and Reapply recover native appearance changes, including manual font and
color edits, after checking adapter replacement support. Integrations provides
backup access and **Restore Previous Native Appearance**; later manual edits remain.
See [recoverable appearance](docs/sdd/recoverable-appearance/DESIGN.md).
