# Displays in Settings

A window-owned DisplayArrangementModel listens for the optional output
capability. Navigation only offers Displays while the capability is available.
The page uses logical sizes, holds its viewport fixed during a drag, and
snaps edges and centers with the same positioning code for arrow keys.
An edge must connect every output to the group. Corners alone do not count.

Drafts remain separate from document edits. Cancel restores the committed
snapshot. Apply sends all positions, then the window presents Keep and Revert
while the compositor owns the deadline. External changes replace obsolete
drafts and explain the reset. Closing the application releases the resource.

Run DisplayArrangement tests for geometry and state transitions. Exercise
settings_controls_acceptance with HOLONIGHT_DISPLAY_ACCEPTANCE set to 0 on
stock labwc and 1 on a private two-output compositor.
