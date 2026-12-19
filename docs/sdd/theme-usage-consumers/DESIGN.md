# Settings and Wallpaper navigation

currentPage alone checks a page. Semantic icons use contentForeground. A focused list or forwarding search field can indicate a keyboard candidate even on the checked page. The section inset and activation handlers remain unchanged.

## Local verification

Both controls runs, Wallpaper opening orders and cold activation passed. Search tests cover separate and coincident targets, Return, Escape and external page requests.

## V3.2b — Bluetooth devices

Only selectedDeviceId commits a device. Saved and nearby rows use HnListDelegate
with currentItemSelects disabled. The name, signal, device glyph and chevron
use the delegate foregrounds. BluetoothStatus accepts an optional foreground
for a selected row, including the status dot and battery. The details panel
keeps its original colors. Pair retains its own button styling and focus.

The presentation tests use a fake backend to check selected content while a
different row has focus, adapter cancellation, Pair dispatch and reconciliation
after updates and removal. Both styles passed locally. The decorative header
uses a passive border.
