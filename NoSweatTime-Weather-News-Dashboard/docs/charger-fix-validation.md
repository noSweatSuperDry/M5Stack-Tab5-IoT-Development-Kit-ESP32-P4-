# Charger correction - 16 November 2026

The user reports charging works with official firmware but fails with this
firmware. Source comparison found IOE2 P5/nCHG_QC_EN missing from initialization;
only P7/CHG_EN was explicitly configured. Startup now drives both controls
with pulls disabled, selects QC (P5 low), waits 50 ms, then enables charging
(P7 high), matching M5Stack's UserDemo HAL sequence. Every setup call checks
its return value. Errors appear on the power screen and in USB diagnostics,
independently of INA226 sample validity.

ESP-IDF build passed (`build-charger-fix.log`); binary size 0x1f6dd0, within
the 6 MiB partition. Host parser/battery tests and UI/navigation tests passed
(`host-charger-fix.log`). These checks do not validate charger electronics.

The corrected build has not been flashed or physically verified. The missing
QC initialization is a candidate cause, not a confirmed hardware diagnosis.
Verify with the same battery, cable and supply that charged under official
firmware: leave the device powered on, check startup reports ESP_OK, then
confirm sustained positive battery current and rising pack voltage over time.
