# Profile avatar and password changes

The Profile header displays the account name and read-only login name. The
keyboard-accessible avatar button opens a picker with installed PNG and JPEG
images from `/usr/share/pixmaps/faces` and an option to browse local files. Both
sources call `ProfileModel::selectAvatar` to prepare the same draft that
`saveAvatar` sends to AccountsService. Closing either picker leaves the draft
as it was. The model keeps the decoded draft until it can decode the saved
`IconFile` reported by AccountsService. Rejected saves and unreadable readback
leave the draft available for retry. A single painted item renders the current
image with a circular crop, and the header shows the login initial if no
avatar can be decoded.

The Profile card shows the saved display name and the read-only username.
Activating Display Name opens a prefilled editor. The editor owns the draft
until submission, retains the entered text after a failure, and returns focus
to the row on close. The Account card contains the keyboard-accessible Password
row.

The password action is enabled for the signed-in local account identified by
AccountsService. Settings launches `/usr/bin/passwd` without a username under
the app’s real user ID. The controller runs one attempt at a time and
recognizes the standard shadow/PAM prompts in the C locale. Each prompt presents
one masked field. Settings clears it after submission or closure and writes the
response to standard input. It reports success after a normal zero exit, and
uses translated status messages without exposing raw tool output. If the
system uses an unsupported prompt, the attempt times out and directs the user
to run `passwd` in a terminal.

Acceptance covers installed-avatar discovery, empty results, keyboard navigation
with Holonight and Fusion, cancelled selections and edits, rejected saves and
unreadable readback followed by retries, and painted pixels after repeated
saves to a single extensionless path. Controller tests use a fake command to cover prompt sequencing, policy
rejection, authentication failure, cancellation, and an unavailable executable.
Real PAM verification uses a disposable local account.
