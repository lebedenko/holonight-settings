# Settings navigation and Bluetooth device management

## Intent

Follow the [Bluetooth mockup](../mockups/bluetooth.png) while preserving the
native window, installed theme, existing destinations and immediate Bluetooth
operations. Keep the 1244 × 800 starting size and 1244 × 480 minimum.

## Window and activation

The raised sidebar spans the window. The content stack and optional preview
share the area above the footer. Bluetooth supplies its own heading and hides
the preview. Dirty state, a running save or unresolved conflicts keep the footer
accessible on Bluetooth.

Settings opts into search on NavPanel. Only the list uses filtered labels.
The page title and external activation use the complete page model, including
Profile when available. Keyboard focus can move among results before activation.
Wallpaper retains its collection model and section labels.

## Device data and operations

BluetoothPage consumes BluetoothController snapshots and owns selection by ID.
It takes the first connected or paired record in controller order when the
selection disappears. A nearby device can also be explicitly selected. The two
list cards reconcile rows by ID to keep focus during discovery. The controller
owns sorting, scan lifetime, pairing prompts and the pair, trust and connect
sequence. The window continues to report page visibility and minimization.

Below a fixed heading and adapter card, independent scrolling gives the lists
45 percent of the usable width and details the remainder. The tabs use the
selected snapshot and the controller's friendly service names. Missing telemetry
is omitted or marked unknown. Forget captures the target ID before confirmation.
No new stored preferences, backend calls or provider changes are required.

## Acceptance

Run the Bluetooth presentation tests with a fake backend and both Settings
control styles. Check selection through updates and removal, pending actions,
pairing cancellation, partial failures, discovery cleanup and missing adapters.
Exercise filtered keyboard activation, external requests, transitions, conflicts
and Wallpaper opening orders. Compare populated views at default, minimum and
mockup sizes, including long names, missing telemetry and larger theme text.
