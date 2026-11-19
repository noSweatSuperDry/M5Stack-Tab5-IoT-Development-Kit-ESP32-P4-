# Network, time, news and weather setup

Connect a 2.4 GHz network using Settings → Wi-Fi. Scanning shows discovered
SSIDs and RSSI; choose one, enter its password, and press OK/connect. Credentials
persist in NVS. Changing any configuration triggers a service reconfiguration;
Wi-Fi reconnects without blocking the UI. Open networks use an empty password.

NTP uses `pool.ntp.org`. Successful synchronization updates the onboard RTC
with UTC. No build timestamp is passed off as current time. A valid retained
RTC can provide time while offline. HTTPS certificate validation is enabled;
correct time and DNS access are required. No insecure fallback is enabled.

Open-Meteo endpoint: `https://api.open-meteo.com/v1/forecast`. Requests include
current temperature, relative humidity, WMO weather code and wind speed, plus
two daily high/low forecasts. Coordinates default to Helsinki; place-name text
is only a display label. Change both coordinates when changing location.
Canonical cached units are Celsius and km/h; display conversion is local.

News accepts RSS 2.0 and Atom with default namespaces. Each of the six feed
slots (one per news tab) has a URL and enabled flag. HTTPS endpoints must return XML directly
with HTTP 200; redirects are intentionally rejected. Headlines are feed
order/latest, never advertised as popularity-ranked trending data.

| Slot | Source | Default URL |
|---|---|---|
| 1 | Custom RSS | empty: set your own in Settings → News feeds |
| 2 | Helsinki Times | `https://www.helsinkitimes.com/?format=feed&type=rss` (the old `.fi` address redirects) |
| 3 | Yle News (English) | `https://yle.fi/rss/news` |
| 4 | Prothom Alo English | `https://en.prothomalo.com/stories.rss` (`/feed/` redirects here) |
| 5 | Google News | `https://news.google.com/rss?hl=en-US&gl=US&ceid=US:en` (top stories, US English edition) |
| 6 | The Daily Star | `https://www.thedailystar.net/taxonomy/term/107/rss.xml` (front page; `/frontpage/rss.xml` redirects here) |

All five publisher URLs returned HTTP 200 RSS without a redirect from the build PC on 19 November 2026,
and the firmware parser read 9-30 headlines from each. Settings saved by earlier firmware (version 3 or
older) switch to this list once on upgrade; Wi-Fi and all other settings are kept.

Default intervals: news 15 minutes, weather 20 minutes. Failure retries use
30 seconds. Timeouts are bounded and response size is capped at 192 KiB.
Old content remains with stale/error indicators. On reset, last known content
loads from `/cache` (a dedicated SPIFFS partition); SD is not required.

Sources: [Open-Meteo documentation](https://open-meteo.com/en/docs),
[Helsinki Times](https://www.helsinkitimes.com), [Yle News](https://yle.fi/news),
[Prothom Alo English](https://en.prothomalo.com), [Google News](https://news.google.com),
[The Daily Star](https://www.thedailystar.net).
