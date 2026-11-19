# Approved dashboard layout

The approved revision uses a native 96px clock, 24px two-line date, 48px temperature,
32px weather conditions and 24px forecast details. Numbered headings, helper
paragraphs, the news status line and the / TAB5 suffix are removed. The news
viewport is 406px tall; the subtitle is DASHBOARD.

News advances down at 12.5px/s, pauses three seconds at the end, and repeats.
Touch and an open hardware drawer pause movement. Category/feed changes restart
from the top. A cyan Wi-Fi icon means Connected; muted means Offline. Tap the
indicator for Wi-Fi diagnostics.

The screenshots under docs/preview are actual LVGL renders with sample data,
not photographs of the device. Tests verify scrolling, touch pause, looping,
Wi-Fi state changes/navigation and 100 navigation cycles without memory loss.
