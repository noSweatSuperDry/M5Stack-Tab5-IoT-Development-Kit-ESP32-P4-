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
slots has a URL and enabled flag. HTTPS endpoints must return XML directly
with HTTP 200; redirects are intentionally rejected. Default BBC endpoints
and the Guardian climate endpoint were checked from the build PC; the test
report distinguishes those checks from device fetches. Headlines are feed
order/latest, never advertised as popularity-ranked trending data.

Default intervals: news 15 minutes, weather 20 minutes. Failure retries use
30 seconds. Timeouts are bounded and response size is capped at 192 KiB.
Old content remains with stale/error indicators. On reset, last known content
loads from `/cache` (a dedicated SPIFFS partition); SD is not required.

Sources: [Open-Meteo documentation](https://open-meteo.com/en/docs),
[BBC RSS feeds](https://www.bbc.co.uk/news/10628494),
[Guardian climate RSS](https://www.theguardian.com/environment/climate-crisis/rss).
