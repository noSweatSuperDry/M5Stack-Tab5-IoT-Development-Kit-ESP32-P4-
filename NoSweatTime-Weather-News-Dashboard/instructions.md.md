# \# NoSweatSuperDry Dashboard

# \## AI Agent — Project Development Specification

# 

# \*\*Project:\*\* NoSweatSuperDry Dashboard  

# \*\*Target device:\*\* M5Stack Tab5  

# \*\*Screen:\*\* 1280 × 720, landscape, touchscreen  

# \*\*Primary framework:\*\* ESP-IDF + LVGL  

# \*\*Language:\*\* C/C++  

# \*\*Status:\*\* Planned development

# 

# \---

# 

# \## 1. Agent Mission

# 

# Design and build a complete embedded dashboard application called \*\*NoSweatSuperDry Dashboard\*\* for the M5Stack Tab5.

# 

# The application must be visually polished, responsive, modular, and optimized for the device's onboard hardware.

# 

# Use the previously designed dark-mode dashboard as the visual reference.

# 

# The solution must ultimately run directly on the Tab5 as firmware, not require a web browser or continuously connected computer.

# 

# Development should be completed in verified stages. Every stage must have working code, build instructions, and clearly defined test results.

# 

# \## 2. Main Screen Design

# 

# \### Layout

# 

# Divide the screen into three functional areas:

# 

# \*\*A. Left panel — Trending News (approximately 55% width)\*\*

# 

# \- Scrollable headlines.

# \- Categories: All, World, Technology, Business, Science, Climate.

# \- Headline, publisher, timestamp and optional thumbnail.

# \- Automatic refresh every 15 minutes.

# \- Tap a headline to open a readable summary.

# \- Indicate loading, offline and stale-data states.

# \- Obtain news from supported RSS feeds or news APIs.

# \- Distinguish genuine popularity-ranked trending articles from ordinary latest headlines.

# 

# \*\*B. Upper-right panel — Time, Date \& Weather\*\*

# 

# \- Large digital clock with seconds.

# \- Full date and day of week.

# \- Configurable timezone, default Europe/Helsinki.

# \- Synchronize time using NTP and onboard RTC.

# \- Current weather conditions.

# \- Temperature, humidity, wind speed and weather icons, subject to data availability.

# \- Short forecast for today and tomorrow.

# \- Configurable weather location.

# \- Weather refresh every 15–30 minutes.

# 

# \*\*C. Lower-right panel — Hardware Tools\*\*

# 

# Display a touch-enabled grid of utilities:

# 

# 1\. Motion Analyzer

# 2\. Sound Monitor

# 3\. Camera / QR Scanner

# 4\. Battery \& Power Monitor

# 5\. Wi-Fi Diagnostics

# 6\. microSD Data Logger

# 7\. RS-485 Diagnostics

# 8\. External Sensor Manager

# 

# Tapping each tool opens its own functional application page. The user must be able to return to the dashboard with one touch.

# 

# \## 3. UI/UX Requirements

# 

# Design language: \*\*Premium dark industrial dashboard\*\*

# 

# \- Background: near-black charcoal.

# \- Cards: dark navy/slate.

# \- Accent: cyan/teal.

# \- Status: green, amber or red where meaningful.

# \- Rounded corners and consistent spacing.

# \- Large, high-contrast typography.

# \- Touch targets at least 56 × 56 pixels.

# \- Smooth scrolling and lightweight transitions.

# \- Consistent navigation and icons.

# \- No excessive animation or unnecessary visual clutter.

# 

# \### Required Screens

# 

# 1\. Main Dashboard

# 2\. News Reader

# 3\. Motion Analyzer

# 4\. Audio Monitor

# 5\. Camera

# 6\. Power Monitor

# 7\. Network Diagnostics

# 8\. Data Logger

# 9\. RS-485 / Sensor Manager

# 10\. Settings

# 

# \### Settings Page

# 

# Allow configuration of:

# 

# \- Wi-Fi credentials

# \- News categories and feeds

# \- Weather location

# \- Timezone and clock format

# \- Screen brightness

# \- News/weather refresh intervals

# \- Units of measurement

# \- Sleep and display timeout

# 

# Save settings persistently.

# 

# \## 4. Firmware Architecture

# 

# Use a modular architecture rather than putting all application logic in the main loop.

# 

# Preferred technologies:

# 

# \- ESP-IDF for firmware and hardware integration.

# \- LVGL for native touchscreen UI.

# \- Official Espressif or M5Stack Tab5 board-support components.

# \- FreeRTOS tasks and queues for background services.

# \- HTTPS for external requests.

# \- NVS for persistent settings.

# \- microSD for optional logging and cached files.

# 

# \### Required Software Modules

# 

# | Module | Responsibility |

# |---|---|

# | UI Manager | Screens, transitions and touch events |

# | Time Service | RTC, NTP and timezone |

# | Weather Service | Fetch, parse and cache forecasts |

# | News Service | Retrieve, filter and cache headlines |

# | Network Manager | Wi-Fi connectivity and reconnection |

# | IMU Service | Accelerometer and gyroscope |

# | Audio Service | Microphone and speaker |

# | Camera Service | Camera preview and image capture |

# | Power Service | Battery and INA226 measurements |

# | Storage Service | microSD and NVS |

# | Settings Manager | Configuration and preferences |

# | Diagnostics | Logging, health and errors |

# 

# Network calls, sensor sampling and file writes must never block the LVGL rendering thread.

# 

# Provide mock-data interfaces so UI development can proceed on a desktop before hardware integration.

# 

# \## 5. Development Phases

# 

# \### Phase 1 — Hardware Discovery and Foundation

# 

# \*\*Tasks\*\*

# 

# \- Study the official Tab5 documentation.

# \- Identify hardware SKU and display/touch-controller revision.

# \- Choose compatible ESP-IDF and BSP versions.

# \- Create a clean firmware project.

# \- Initialize display, touchscreen, memory and logging.

# \- Establish a repeatable build and flashing workflow.

# 

# \*\*Acceptance:\*\* Project builds successfully. On physical hardware, the display boots and touchscreen interactions respond correctly.

# 

# \### Phase 2 — Complete UI Prototype

# 

# \*\*Tasks\*\*

# 

# \- Implement the main dashboard.

# \- Create all navigation and application screens.

# \- Add cards, icons, typography and UI components.

# \- Implement scrolling, touch events and transitions.

# \- Use realistic but clearly labelled mock data.

# \- Produce a desktop preview or screenshots.

# 

# \*\*Acceptance:\*\* All screens can be navigated without crashes, even when network and sensors are unavailable.

# 

# \### Phase 3 — Live Clock, Weather and News

# 

# \*\*Tasks\*\*

# 

# \- Implement Wi-Fi configuration and reconnection.

# \- Integrate RTC and NTP synchronization.

# \- Integrate a suitable weather API, such as Open-Meteo.

# \- Add configurable news RSS/API sources.

# \- Implement parsing, timeouts, caching and refresh.

# \- Handle empty feeds, duplicated headlines and network failure.

# \- Keep last-known information visible with a stale-data indicator.

# 

# \*\*Acceptance:\*\* Time, weather and news display real information and recover after disconnection.

# 

# \### Phase 4 — Built-in Sensor Tools

# 

# \*\*Tasks\*\*

# 

# Implement individually tested tools:

# 

# \*\*Motion Analyzer\*\*

# \- X/Y/Z accelerometer values.

# \- Gyroscope readings.

# \- Live visual graphs.

# \- Orientation and movement detection.

# 

# \*\*Sound Monitor\*\*

# \- Microphone input level.

# \- Waveform visualization.

# \- Optional short audio recording.

# \- No unsupported calibrated dB claims.

# 

# \*\*Camera\*\*

# \- Camera preview.

# \- Capture snapshots.

# \- Save to microSD.

# \- QR decoding if the chosen software stack supports it reliably.

# 

# \*\*Battery \& Power\*\*

# \- Battery presence and voltage.

# \- Charging/discharging state.

# \- Available current and power readings.

# \- Battery percentage only when a validated estimation method exists.

# 

# \*\*Network Diagnostics\*\*

# \- Wi-Fi status.

# \- IP address.

# \- RSSI/signal strength.

# \- Connection diagnostics.

# 

# \*\*Acceptance:\*\* Every implemented tool displays real device values and handles hardware errors safely.

# 

# \### Phase 5 — Connectivity and Expansion

# 

# \*\*Tasks\*\*

# 

# \- Enable microSD data logging.

# \- Export logs as CSV.

# \- Add RS-485 communication diagnostics.

# \- Add external I²C sensor discovery and supported drivers.

# \- Provide clear connection details for expansion modules.

# \- Add configurable sampling and logging intervals.

# 

# External temperature, humidity, CO₂ or pressure measurements are optional and must be enabled only when compatible hardware is connected.

# 

# \*\*Acceptance:\*\* Supported external interfaces operate reliably without disrupting the main dashboard.

# 

# \### Phase 6 — Optimization and Validation

# 

# \*\*Tasks\*\*

# 

# \- Reduce RAM and PSRAM usage.

# \- Measure rendering performance and touch latency.

# \- Detect memory leaks and task failures.

# \- Validate Wi-Fi reconnection.

# \- Run extended stability testing.

# \- Test sleep, wake and brightness control.

# \- Check behavior with and without a battery.

# \- Verify offline operation and error recovery.

# \- Validate compatibility with the actual Tab5 hardware revision.

# 

# \*\*Acceptance:\*\* A 24-hour continuous-operation test completes without crashes, unrecoverable errors or progressive memory loss.

# 

# \### Phase 7 — Final Release

# 

# \*\*Deliverables\*\*

# 

# \- Complete source code.

# \- ESP-IDF project configuration.

# \- Documented dependencies.

# \- Firmware binaries.

# \- Build and flash instructions.

# \- Hardware compatibility notes.

# \- API setup documentation.

# \- UI screenshots.

# \- Test report.

# \- Known limitations and future improvements.

# 

# \## 6. Suggested Project Structure

# 

# ```text

# NoSweatSuperDry-Dashboard/

# ├── README.md

# ├── CMakeLists.txt

# ├── sdkconfig.defaults

# ├── main/

# │   ├── main.cpp

# │   ├── app\_controller.cpp

# │   └── CMakeLists.txt

# ├── components/

# │   ├── dashboard\_ui/

# │   ├── time\_service/

# │   ├── weather\_service/

# │   ├── news\_service/

# │   ├── network\_manager/

# │   ├── sensor\_manager/

# │   ├── audio\_service/

# │   ├── camera\_service/

# │   ├── power\_service/

# │   └── storage\_service/

# ├── assets/

# │   ├── icons/

# │   ├── fonts/

# │   └── images/

# ├── tests/

# ├── docs/

# └── tools/

# ```

# 

# \## 7. Mandatory Agent Rules

# 

# 1\. Use actual hardware documentation. Never guess GPIO mappings, register addresses or pin assignments.

# 2\. Check display-controller revisions before selecting drivers.

# 3\. Prefer maintained upstream BSP components over custom drivers.

# 4\. Never fabricate real-time sensor readings or API responses.

# 5\. Keep all feature modules independently testable.

# 6\. Avoid hardcoding Wi-Fi passwords or API keys.

# 7\. Validate HTTPS certificates.

# 8\. Handle unavailable peripherals gracefully.

# 9\. Separate completed, simulated and untested functionality in documentation.

# 10\. Never claim physical hardware validation unless testing was actually performed.

# 

# \## 8. Minimum Viable Product (MVP)

# 

# The first release must include:

# 

# \- Working native LVGL touchscreen dashboard.

# \- Functional navigation and settings.

# \- Accurate time and date.

# \- Online weather.

# \- Real news headlines.

# \- Wi-Fi connection management.

# \- Working BMI270 motion analyzer.

# \- Basic battery/power information where supported.

# 

# Camera, advanced audio, RS-485, QR scanning and additional external sensors may follow in subsequent releases.

# 

# \## 9. Agent Working Procedure

# 

# For each phase:

# 

# 1\. Review relevant hardware and software documentation.

# 2\. Write a short implementation breakdown.

# 3\. Implement actual code.

# 4\. Build and resolve compilation errors.

# 5\. Run available automated or simulated tests.

# 6\. Document what was verified and what requires physical hardware.

# 7\. Commit the working milestone when a repository is available.

# 8\. Proceed to the next phase.

# 

# Do not stop at creating mockups or placeholder interfaces. The final objective is a usable, maintainable Tab5 firmware application.

# 

# \*\*Initial instruction:\*\* Begin with Phase 1. Establish the ESP-IDF project and demonstrate reliable display/touch support before integrating online data or sensor features.



