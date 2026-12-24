# Connector-aware wallpaper picker

The selector keeps its QML index interface. The controller preserves the selected
connector across list changes and clears the target on removal until explicitly selected.
The Shell package resolves both the applied thumbnail and the pending preview.

The first individual edit captures effective legacy paths by visible connector in memory.
Explicit edits are separate so only newly selected files require decoding. Apply includes
both fields in one document patch, retaining the original legacy value for individual edits.
Discard drops the capture. Shared Apply replaces the list and clears even offline overrides.

Reload adopts disk changes when clean. For conflicts, Reload drops edits and Keep pending
reapplies selections over the latest document. Test with synthetic connectors, absent files,
reordering, unplugged targets, storage failures and concurrent edits. Run both opening orders
and verify that the applied image reaches Appearance.
