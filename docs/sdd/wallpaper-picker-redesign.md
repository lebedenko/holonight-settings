# Wallpaper picker redesign

## Intent

Make browsing visual while keeping the complete image and pending display
assignment visible. The [mockup](../mockups/change-wallpapers.png) guides the
layout. Native window controls, the active HoloNight palette, and the existing
collections and display options remain authoritative.

## Decisions and interfaces

- Keep the 1240 × 800 window and 960 × 640 minimum. A shared header sits above
  independent navigation, gallery and preview scroll areas. Close and Apply
  remain outside the scrolling content.
- NavPanel accepts optional header visibility, a section index and a section
  title. Settings keeps its header and has no section break by default.
- HnThumbnailDelegate crops only the gallery image. The accessible name and
  tooltip retain the title. Keyboard focus can move independently of the pending
  selection, which has a checkmark and outline.
- HnPreviewFrame fits the whole image. Letterboxing preserves the composition
  across aspect ratios. The heart updates library preferences immediately.
  Close discards pending display assignments through the existing close handler.
- The [original picker contract](dedicated-wallpaper-picker.md) still governs
  activation, scanning, configuration writes and conflict resolution.

## Acceptance

The opening-order tests exercise three columns at default size, two at minimum,
keyboard selection, image fill modes, favorites, empty and error states, display
targeting, Close and Apply. Set WALLPAPER_CAPTURE_DIR to an existing absolute
directory when running one opening order to inspect populated captures. Check
both theme variants, title elision and visibility of the bottom actions.
