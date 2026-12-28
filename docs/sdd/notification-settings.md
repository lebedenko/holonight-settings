# Notification settings

Loading Notifications creates a page-local asynchronous client for
`org.holonight.Shell.NotificationSettings1` on the Shell session service.
It requests a JSON snapshot on entry and on `Changed`. A service owner
change clears the view and invalidates outstanding replies. Unavailable
or incompatible services leave a retry action.

Edits send the application name and a boolean or urgency index to Shell.
The indices 0–3 mean All, Block Low, Block Normal and Block Low+Normal.
A failed edit displays an error and refreshes the controls from Shell.
The page never stages edits. Save and Discard remain accessible when
other pages have pending work.

Window acceptance covers discovery, all four choices, a rejected edit,
a daemon conflict, disconnection, reconnection and pending changes.
