# Clock Core (`core/`)

The product brain of `project-clock`. It separates pure domain logic (`core/model`) from D-Bus/service I/O (`core/runtime`) and includes a non-destructive legacy migration tool (`core/import`).

## Rules

- **All product logic lives here**: clock rules, triggers, schedules, watchface navigation, and policy (including deciding which service `Health()` problems become user notifications) belong in `core/`—never in `services/`, `hmi/`, or `gateway/`.
- **Strict model vs. runtime split**:
  - `core/model` must stay 100% pure C++20: zero I/O, zero D-Bus, zero Qt, and zero direct wall-clock calls. All behavior is expressed as deterministic `reduce(State, Event) -> vector<Effect>`.
  - `core/runtime` owns all D-Bus adapters, timers, persistence calls, and effect execution.
- **Sole caller of `org.bee.*` services**: only `core/runtime` talks to `audio`, `store`, `backlight`, `sensors`, `notification`, and `health` on behalf of the product. HMI and gateway talk exclusively to `org.bee.Clock`.
- **Non-blocking & degraded-mode resilient**: bound every service call with a deadline, never block the reducer or clients waiting on a service, and keep independent features working when optional services are missing (e.g., a missing SCD40 must not stop the clock).
- **Clean recovery & idempotency**: watch `NameOwnerChanged` to invalidate stale handles on owner loss, check `Info()` version compatibility on new owners, reconcile desired state (e.g., restore volume/brightness), and never blindly replay non-idempotent effects (chimes, uploads, notifications, power actions) on timeout.
- **Crash-safe persistence**: when creating an app, write `settings/apps/<id>` *before* adding the ID to `settings/app-order`; when deleting, remove the ID from `settings/app-order` *before* deleting the record.
- **Sender-based permissions**: derive caller permissions from the D-Bus sender identity, never from a role field supplied in command JSON.

## Subdirectories

| Directory | Target | Role |
| --- | --- | --- |
| [`model/`](./model) | `bee_clock_model` (static lib) + `bee_clock_model_tests` | Pure C++20 state machine with zero I/O, zero D-Bus, and zero Qt dependencies. |
| [`runtime/`](./runtime) | `clock-core` | D-Bus coordinator exposing `org.bee.Clock` (`/org/bee/Clock`) and `org.bee.Service`, driving all six `org.bee.*` services. |
| [`import/`](./import) | `clock-import` | One-shot CLI tool to validate and import legacy `config.json` + media files into `org.bee.Store`. |

---

## 1. Pure Domain Model (`core/model/`)

- **Files**: [`Applications.h`](./model/Applications.h) / [`Applications.cpp`](./model/Applications.cpp), [`Model.h`](./model/Model.h) / [`Model.cpp`](./model/Model.cpp), [`tests/ModelTests.cpp`](./model/tests/ModelTests.cpp).
- **Design**: deterministic `reduce(State, Event) -> vector<Effect>` state machine.
- **Key concepts**:
  - **Split `AppType` vs. `Watchface`** (aligned with `splitconfig`): an `Application` has an `AppType` (`Clock`, `Countdown`, `Countup`, `Environment`, `DateFrame`, `PhotoFrame`, `Pendulum`) and a `Watchface` (`AnalogClock`, `SevenSegment`, `Countdown`, `RoundProgressBar`, `Canary`, `Environment`, `DateFrame`, `PhotoFrame`, `Pendulum`), plus per-app colors (`baseColor`, `accentColor`, `hourColor`, `minuteColor`, `secondColor`), `background` image, `backgroundOpacity`, and `targetTimestamp`.
  - **Typed factories**: `makeDefaultClockApp()`, `makeDefaultCountupApp()`, etc.
  - **Duration breakdown**: computes years, weeks, days-in-week, total days, hours, minutes, seconds, and finished state for countdown/countup apps.
  - **Hourly chimes & scheduling**: tracks occurrence keys so chimes fire at most once per hour occurrence and survive restarts without replaying missed chimes.
  - **Navigation**: `Next`, `Previous`, `Select` across enabled apps only; automatically falls back if the active app is disabled or deleted.
- **Testing (L0, sub-second, no Docker needed)**:
  ```sh
  sh core/model/test.sh
  ```

---

## 2. D-Bus Runtime (`core/runtime/`)

### D-Bus Contract
Defined in [`runtime/contracts/org.bee.Clock.xml`](./runtime/contracts/org.bee.Clock.xml) on bus name `org.bee.Clock`, object path `/org/bee/Clock`:

- **`org.bee.Service`**: `Info()`, `Health()`, `SelfTest()` (version from [`../cmake/BeeVersion.cmake`](../cmake/BeeVersion.cmake)).
- **`org.bee.Clock` methods**:
  - `GetState() -> (revision, snapshot_json)` — full view snapshot for HMI and Gateway, including active app, system settings, sensor readings, active toast, and `service_versions`.
  - `Dispatch(command_json) -> result_json` — single JSON command entrypoint.
  - `GetApp(id) -> app_json` — per-app configuration record.
  - `ListMedia() -> media_json` — lists files in the `media` collection.
  - `UploadMedia(name, fd) -> (stored_name, size)` — validates and stores a read-only media FD into `org.bee.Store`.
  - `OpenMedia(name) -> fd` — returns a read-only FD for HMI/Gateway rendering.
- **`org.bee.Clock` signals**:
  - `StateChanged(revision)` — monotonically increasing revision; clients ignore stale revisions.
  - `AppChanged(id)` — emitted on app create/update/toggle.
  - `TimeChanged(timestamp, uptime, display)` — 1 Hz tick.
  - `EnvironmentChanged(sample_json)` — emitted on sensor updates.

### Supported `Dispatch` Commands
Every command is a JSON object with a `"type"` string and optional `"correlation_id"`:

| Command `type` | Key fields | Notes |
| --- | --- | --- |
| `set_volume` | `volume` (`0..100`) | Persists to settings and forwards to `org.bee.Audio`. |
| `set_brightness` | `brightness` (`0..100`) | Persists to settings and forwards to `org.bee.Backlight`. |
| `set_theme` | `hour_color`, `minute_color`, `second_color`, `pendulum_bg_color`, `pendulum_rod_color`, `pendulum_bob_color` | `#RRGGBB` hex colors. |
| `start_setup` / `complete_setup` | — | Toggles `setup_complete`. |
| `set_timezone` | `timezone` (string, `<= 64` chars) | Persists and applies `TZ`. |
| `next_app` / `prev_app` / `select_app` | `id` (for `select_app`) | Navigates enabled watchfaces. |
| `create_app` / `update_app` | `id`, `app_type`, `watchface`, `title`, colors, `background`, `background_opacity`, `timestamp`, ... | **Note**: uses `"app_type"` (not `"type"`) to avoid colliding with the Dispatch command `"type"` key. |
| `delete_app` / `toggle_app` / `reorder_apps` | `id` / `enabled` / `order` (`string[]`) | Crash-safe ordering: `create_app` writes app record before `app-order`; `delete_app` updates `app-order` before deleting record. |
| `preview_audio` / `stop_audio` | `name` (for `preview_audio`) | Queues audio preview or stops all playback. |
| `refresh_sensors` / `refresh_health` / `refresh_diagnostics` | — | Forces on-demand poll of sensors, health/notifications, or peer `org.bee.Service.Info`/`Health` versions. |
| `ack_notification` / `dismiss_notification` | `id` (`> 0`) | Forwards to `org.bee.Notification.Manage`. |
| `step_time` | `utc`, `monotonic_elapsed`, `trusted`, `local_hour/minute/second`, `hour_occurrence_key` | **Only enabled with `--sim-clock`**; returns `PermissionDenied` otherwise. |

### Internal Module Layout (`core/runtime/src/`)
- `main.cpp` — thin entrypoint (~35 lines).
- `Config.{h,cpp}` — CLI parsing and service version compatibility check (`isCompatibleServiceVersion`).
- `Runtime.{h,cpp}` — owns model `State`, adapters, 1 Hz timer loop, and effect execution.
- `DbusServer.{h,cpp}` — registers `org.bee.Service` and `org.bee.Clock` on `sdbus-c++`.
- `CommandHandler.{h,cpp}` — validates and executes all `Dispatch` JSON commands.
- `Serializer.{h,cpp}` — `nlohmann/json` serialization/deserialization for state snapshots, settings, and app records.
- `adapters/` — one focused adapter per peer service:
  - `StoreAdapter` (`settings/system`, `settings/app-order`, `settings/apps/<id>`, `clock-state/*`, `media/*`)
  - `FileOccurrenceStore` (fallback occurrence persistence when running without `--use-store`)
  - `AudioAdapter`, `BacklightAdapter`, `SensorsAdapter`, `HealthAdapter`, `NotificationAdapter`
  - `ServiceDirectoryAdapter` (queries `org.bee.Service.Info`/`Health` across attached services to populate `service_versions` in `GetState()`)

### CLI Options
```text
clock-core (--use-store | --media-dir PATH --occurrence-file PATH)
           [--bus system|session]
           [--sim-clock]
           [--webapp-url URL]
           [--initial-volume 0..100]
```

---

## 3. Legacy Importer (`core/import/`)

- **Binary**: `clock-import`
- **CLI**: `clock-import --source-config PATH [--source-media DIR] [--bus system|session]`
- **Behavior**: parses and validates a legacy `config.json` and optional media directory completely in memory before writing anything to `org.bee.Store`. Non-destructive to the source files.

## Useful Things to Know

- **Store key schema**: `clock-core` stores global settings under `settings/system`, ordered app IDs under `settings/app-order`, and individual app configs under `settings/apps/<id>`.
- **Degraded operation**: `clock-core` degrades gracefully when optional services (`audio`, `backlight`, `sensors`, `notification`, `health`) are unavailable on D-Bus, reporting their status in `GetState()` and re-syncing when they appear.
- **JSON key ordering**: `nlohmann/json` serializes object keys alphabetically.
- **Integration tests**: `sh simulator/next/test.sh` runs all `core` integration tests (`p2-core-hmi-audio`, `p3-store-core-audio-hmi`, `p4-gateway-hmi`, `p5-p6-full-stack`, `legacy-import`).
- **Code style**: C++20, `-Wall -Wextra -Wpedantic -Werror`, full variable names (no abbreviations), formatted with [`../.clang-format`](../.clang-format).
