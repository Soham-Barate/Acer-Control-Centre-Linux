# DESIGN SYSTEM — Acer Control Center (Windows CC40 Style 1 Fidelity)

**Target Product:** Acer Control Center (Native Qt6 / C++20 on CachyOS / Arch Linux KDE Plasma 6 Wayland)  
**Visual Architecture:** Open-source high-DPI `QPainter` vector gauges and custom SVGs (`assets/icons/`) inspired by dark cockpit telemetry layouts  
**Primary Reference Hardware:** Acer ALG AL15G-52 (Insyde BIOS `1.07.01RAC7`, EC `7.3`)

---

## 1. Visual Direction & Philosophy
Reconstruct the genuine Windows **Control Center Style 1 (`CC40.exe`)** look-and-feel without SaaS card rounding, glowing SaaS pill soup, or 228px left-hand text sidebars:
- **True Pitch-Black Cockpit (`#000000`):** Telemetry opens directly on `#000000` so glowing cyan radial arcs, thermal spectrum rings, and neon wireframe icons carry primary hierarchy.
- **Sharp Rectangular Structural Framing (`0px` radius):** Structural modules (`Memory and storage`, `GPU switch`, `Configuration`, FlexiCharger/Cooling panels) use `box_system_short.png` geometry: sharp `0px` corners, a solid silver-gray header divider (`#8A94A3`), and `1px dotted #525B68` left/right/bottom perimeters.
- **Icon-First Horizontal Module Bar:** Top-left horizontal square icon bar matching `Control Center` Figure 1 (`btn_system.png`, `btn_led.png`, `btn_flexicharger.png` + hardware tabs with `btn_menu_selected.png` metallic top-edge glow).

---

## 2. Color Tokens (WCAG Verified against `#000000`)

| Token | Hex | Contrast vs `#000000` | Usage |
|---|---|---|---|
| `--bg-canvas` | `#000000` | Base | Main window background, open hero stage, box interiors |
| `--bg-titlebar` | `#060709` | — | Top window title + module icon bar |
| `--bg-control` | `#0C0F14` | — | Inputs, spinboxes, combo boxes, subtle hover fills |
| `--border-header` | `#8A94A3` | ~6.7:1 | Solid 1px horizontal divider below box titles |
| `--border-dotted` | `#525B68` | ~3.0:1 | 1px dotted perimeter around lower/secondary boxes |
| `--text-primary` | `#F4F7FB` | 19.6:1 | Large numerical readouts (`4259 MHz`), active labels |
| `--text-secondary` | `#B8C2CF` | 11.4:1 | Units (`MHz`, `°C`, `RPM`, `%`), body descriptions |
| `--text-muted` | `#8490A0` | 6.3:1 | Subtitles, inactive tab labels, axis labels (passes >=4.5:1) |
| `--accent-cyan` | `#00CCFF` | 11.4:1 | Primary CC40 cyan: active mode, sub-labels, ticks, checkmarks |
| `--accent-green` | `#00FF53` | 15.1:1 | Low/healthy temp arc, FlexiCharger healthy feedback |
| `--accent-amber` | `#FFB800` | 12.1:1 | Warm thermal band (~65–84°C), warning status |
| `--accent-red` | `#FF3B30` | 5.3:1 | High thermal band (>=85°C), error/critical alerts |
| `--track-dark` | `#242933` | — | Unlit slanted meter ticks & unlit 270° gauge arcs |

---

## 3. Typography Scale & Alignment

- **Primary Font Family:** `"Segoe UI", "Noto Sans", "Inter", sans-serif` (light/regular for hero numbers matching WPF Style 1 thin chrome look; `Qt::AlignRight` + tabular figures for live changing numbers).
- **Monospace Family:** `"JetBrains Mono", "Noto Sans Mono", monospace` (diagnostics, PCI bus IDs, EC registers).

| Role | Size | Weight | Style |
|---|---|---|---|
| App Title / View Header | `19–22px` | `300–400` (Light/Regular) | Title Case (`System`, `FlexiCharger`, `LED Keyboard`) |
| Hero Primary Readout (`4259`, `2623`) | `30–34px` | `300` (Light) | White `#F4F7FB`, tabular nums, tight unit suffix (`MHz`, `°C`, `RPM`) |
| Section Box Header | `12px` | `500–600` | Clean `#E6EDF5`, left-aligned above solid divider |
| Cyan Telemetry Micro-label | `11px` | `400` | `#00CCFF` (`CPU clock speed`, `CPU fan speed`, `Temperature`) |
| Body / Option Label | `12–13px` | `400` | `#DCE3EC`, `>=4.5:1` contrast |
| Scale / Axis Label | `10px` | `400` | `#8490A0` |

---

## 4. Custom Vector Components

1. **Top Navigation Chrome (`MainWindow`):**
   - Caption strip (`28px`): centered `Control Center`, compact status strip (`Verified/Experimental/Unsupported` compatibility pill, `AC • %`, active mode).
   - Module Icon Strip (`48px` height): Left horizontal row of `56x44px` module buttons rendered with monochrome `assets/icons/nav_*.svg` icons and cyan top-edge gradient highlight when checked. `pageCount() == 8` and `selectPage(0..7)` remain unchanged.
2. **Sharp Dotted-Frame Box (`CardWidget`):**
   - `0px` radius, `#000000` interior, `29px` title compartment separated by `1px solid #9AA3AE`, and `1px dotted #707070` border on left/right/bottom edges.
3. **Hero Radial Gauge (`HeroDualArcDial`):**
   - Pure high-DPI `QPainter` rendering: radial cyan/violet flare rays, left `0..7 x1000 MHz` scale with cyan sweep & starburst needle, right green-to-red thermal spectrum arc with marker triangle, clickable `CPU`/`GPU` orb, and `ic_clock.svg` / `ic_temperature.svg` badges.
4. **Slanted-Tick Meter & Slider (`SegmentedMeterBar` & `HatchedSliderWidget`):**
   - Renders 45° forward-slanted parallelogram ticks (`///`) across `#1E242E` unlit track, lit `#00CCFF` / thermal accent ticks, plus hollow pentagon thumb handle below the bar with min/max labels.
5. **Memory / Storage 270° Open Rings (`RingGaugeWidget` & `ArcGaugeWidget`):**
   - Renders 270° open tick dial with glowing active sweep arc, needle indicator, large centered `%`, and clean label + capacity underneath.
6. **Square Checkboxes (`QCheckBox` / `QRadioButton`):**
   - Sharp `16x16px` open-corner square SVG indicators (`assets/icons/cb_unchecked.svg` / `assets/icons/cb_checked.svg`).
7. **LED Keyboard Rainbow Horizon & Effect Grid (`RgbPage`):**
   - Horizontal full-width `3px` rainbow gradient separator between pure vector interactive laptop zone preview (`0xf0`..`0xf3`, `0xf6`) + color swatches and bottom effect dock (`assets/icons/fx_*.svg`, speed slider, `0..4` brightness slider).

---

## 5. Layout Grids & Responsive Targets
- **Primary Desktop Verification Resolution:** `1920x1080` (and clean fit down to `1120x700` minimum window size with zero clipping or horizontal overflow).
- **Overview (`System`) 3-Row Balanced Proportion:**
  - Row 1 (`~60px`): Left `System` + CPU/GPU hardware strings | Center `Performance · Entertainment · Quiet` tabs | Right `FAN speed control` header (`ic_fan.svg`).
  - Row 2 (`~360px` open hero on `#000000`): `Left 28%` CPU/GPU large stats & slanted usage bars | `Center 44%` `HeroDualArcDial` | `Right 28%` Automatic/Noiseless/Max/Custom fan checkboxes beside huge `RPM` readouts & slanted `CPU FAN`/`GPU FAN` bars.
  - Row 3 (`~215px` bottom strip w/ `<` `>` flip): 3 equal sharp dotted boxes (`Memory and storage` | `GPU switch` | `Configuration` icon-switched slider + battery readout), flippable via `< System Cards` / `Thermal Chart >` to live Thermal & Fan Telemetry Chart.

---

## 6. Interactive States
Every clickable element exposes distinct **Default**, **Hover** (`#141A22` surface / `#33D6FF` border), **Selected/Checked** (`#00CCFF` accent + radial/top-edge glow), **Pressed** (`#0099CC` / subtle inset), **Focused** (`1px solid #00CCFF`), and **Disabled** (`#3B4350` muted chrome, clear tooltip explaining hardware locks such as `alg_fan` absent or Reactive HID absent).
