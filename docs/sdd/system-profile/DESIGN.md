# System profile editor

The Profile page is available when AccountsService supplies the current user's
account. The Settings window owns the model so drafts and save results survive
navigation. Display name and avatar have independent drafts and save actions.
A successful save triggers a fresh read. External changes update fields without
drafts, and failed saves keep their drafts available for retry.

The model uses the system bus and binds requests to the current daemon owner.
AccountsService handles authorization and stores the profile. Settings decodes
local PNG and JPEG images and passes a temporary PNG to the daemon. The preview
and pending save retain the file while they need it.

The private-bus tests exercise profile reads, independent saves, authorization
denial, image validation, and owner loss and recovery.
