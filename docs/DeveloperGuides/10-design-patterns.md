# 10 — Design Patterns and Architectural Idioms

Document version 1.0 — 2026-12-11.

This guide is the implementation-oriented index of design patterns used by the
TinyControlBoard firmware, Raspberry Pi Python services, and Bluetooth/Android
components. It describes patterns that are visible in the current source; it
does not assume that every class whose name resembles a pattern uses the
canonical implementation.

The first column identifies the pattern family and its classification. “GoF”
means one of the patterns from *Design Patterns: Elements of Reusable Object-Oriented
Software*. The other entries are established architectural, enterprise,
concurrency, or language-specific idioms.

For component responsibilities and runtime flows, also read the
[system architecture](../01-system-architecture.md), [ESP32 guide](03-esp32-developer-guide.md),
[Raspberry Pi guide](04-rpi-developer-guide.md), [Android guide](02-android-developer-guide.md),
and [communication protocol](05-communication-protocol.md).

## Pattern inventory

| Pattern / classification | Where used | How it is used | Reference |
| --- | --- | --- | --- |
| **Command** — GoF behavioral | **C++:** [`IAction`](../../lib/input/actions/IAction.hpp), [action implementations](../../lib/app/commands/), [`ActionProcessor`](../../lib/app/actionProcessor.cpp); **Python:** [`COMMAND_HANDLERS`](../../scripts/rpi/home/antho/uart5_listener.py); **Bluetooth:** command bytes are decoded by [`BleProtocol`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/ble/BleProtocol.kt) and converted to firmware action objects. | The C++ request is represented as an `IAction` carrying command ID, parameters, and an `execute(ActionContext&)` operation. Python represents commands as handler callables in an ID-to-function map. The Android side serializes requests; it does not create full command objects. | [Command](https://refactoring.guru/design-patterns/command) |
| **Simple Factory / creation function** — creational idiom; not the GoF Factory Method unless subclasses control creation | **C++:** [`createAction`](../../lib/app/ActionFactory.cpp); **Python:** [`make_select_panel_handler`](../../scripts/rpi/home/antho/panel_control.py) and the wrapper in [`uart5_listener.py`](../../scripts/rpi/home/antho/uart5_listener.py). | `createAction()` classifies a command and returns the appropriate concrete `IAction`. `make_select_panel_handler()` closes over a panel index and returns a callable with the common handler signature. | [Factory comparison](https://refactoring.guru/design-patterns/factory-comparison) |
| **Strategy** — GoF behavioral | **C++:** [`IActionSource`](../../lib/input/actions/buttonAction.hpp) and `SimpleCommandAction`, `DynamicToggleAction`, `DynamicTimedAction`, and `DynamicRotaryAction` in [`actionTemplates.hpp`](../../lib/input/actions/actionTemplates.hpp). | Input behavior is selected per button through interchangeable source objects implementing `produce(bool)`. The dispatcher does not need to know whether a button is simple, toggle, timed, or rotary. | [Strategy](https://refactoring.guru/design-patterns/strategy) |
| **Policy / table-driven Strategy variant** — behavioral idiom | **C++:** [`ActionCommandRoutingPolicy.hpp`](../../lib/app/ActionCommandRoutingPolicy.hpp), [`PowerStateTransitionPolicy.hpp`](../../lib/power/PowerStateTransitionPolicy.hpp), and `LedPolicy` in [`ControlBoardInputDispatcher.hpp`](../../lib/app/ControlBoardInputDispatcher.hpp). | Routing, power transitions, and LED press/release behavior are separated into small policy decisions so handlers remain focused on execution. | [Strategy](https://refactoring.guru/design-patterns/strategy) |
| **Adapter** — GoF structural | **C++:** [`SerialUartCommandSink`](../../lib/app/SerialUartCommandSink.hpp) adapts `UartTransport` to `IUartCommandSink`; **Android:** [`ButtonPanelAdapter`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/ui/ButtonPanelAdapter.kt) and the other `RecyclerView` adapters adapt model collections to Android views; the `BoardBleManager` write helper adapts the pre/post Android 13 GATT API. | The app-facing dispatcher depends on a narrow sink interface instead of UART details. UI adapters convert `GridItem`, `LibraryEntry`, and other models into `ViewHolder` rows. Version-specific BLE writes are hidden behind one helper. | [Adapter](https://refactoring.guru/design-patterns/adapter) |
| **Facade** — GoF structural | **C++:** [`UartTransport`](../../lib/hal/uart/serial.hpp), [`BleServer`](../../lib/ble/BleServer.hpp), and [`ControlBoard`](../../lib/app/ControlBoard.hpp); **Android/Bluetooth:** [`BoardBleManager`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/ble/BoardBleManager.kt). | `UartTransport` combines UART, handshake, RX pump, and heartbeat monitoring. `BleServer` hides NimBLE details. `ControlBoard` coordinates firmware startup. `BoardBleManager` exposes scanning, connection, commands, and state flows without requiring screens to manipulate Android GATT callbacks. | [Facade](https://refactoring.guru/design-patterns/facade) |
| **Singleton** — GoF creational | **C++:** [`UartTransport::getInstance`](../../lib/hal/uart/serial.cpp), [`StandardRelay::getInstance`](../../lib/hal/relay/relay.hpp), shared instances from [`ledManager`](../../lib/indicators/ledManager.cpp); **Bluetooth/Android:** [`BoardBleManagerHolder`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/ble/BoardBleManagerHolder.kt); **Python:** module-level `_state` objects in [`library_browser.py`](../../scripts/rpi/home/antho/library_browser.py) and [`panel_control.py`](../../scripts/rpi/home/antho/panel_control.py) are singleton-like module state, not enforced class singletons. | Hardware resources and BLE connection state must have one shared instance. The Android holder uses double-checked synchronized initialization so activities share the same manager. Python state is shared through module import identity. | [Singleton](https://refactoring.guru/design-patterns/singleton) |
| **State / finite-state machine** — GoF-related behavioral pattern and runtime model | **C++:** [`ControlBoardPowerState`](../../lib/power/powerState.hpp), [`evaluatePowerTransition`](../../lib/power/PowerStateTransitionPolicy.hpp), and [`PowerStateTransitionHandler`](../../lib/power/PowerStateTransitionHandler.cpp); **Android/Bluetooth:** [`ConnectionState`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/ble/ConnectionState.kt) and the transitions in `BoardBleManager`. | Firmware models `OFF`, `TURNING_ON`, `ON`, sleep, and transitional power states; transition rules determine relay sequences. Android models scan/connect/error/disconnect states with a sealed hierarchy. These are finite-state models; behavior is centralized in handlers rather than delegated to one class per state. | [State](https://refactoring.guru/design-patterns/state) |
| **Observer / Event-Subscriber / Listener** — GoF behavioral | **C++:** button, rotary, UART RX, heartbeat-timeout, and BLE callbacks in [`ControlBoardBootstrap.cpp`](../../lib/app/ControlBoardBootstrap.cpp), [`UartTransport`](../../lib/hal/uart/serial.hpp), [`BleGatt.cpp`](../../lib/ble/BleGatt.cpp), and [`BleGap.cpp`](../../lib/ble/BleGap.cpp); **Android/Bluetooth:** `StateFlow` publication in `BoardBleManager`, `MainViewModel` collectors, and Android GATT/scan callbacks; **Python:** GPIO edge and UART loops are listener-style entry points rather than a general subscription framework. | A publisher invokes registered callbacks or emits a new flow value when hardware/protocol events occur. UI code observes shared state and BLE notifications, while the firmware bridges callbacks into action processing. | [Observer](https://refactoring.guru/design-patterns/observer) |
| **Mediator / Controller** — GoF behavioral | **C++:** [`ControlBoard`](../../lib/app/ControlBoard.cpp) and [`ActionProcessor`](../../lib/app/actionProcessor.cpp); **Python:** [`uart5_listener.py`](../../scripts/rpi/home/antho/uart5_listener.py); **Android/Bluetooth:** [`BoardBleManager`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/ble/BoardBleManager.kt) and [`MainViewModel`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/viewmodel/MainViewModel.kt). | These controllers coordinate otherwise independent components and communication directions. `ActionProcessor` prepares `ActionContext`; the Python listener maps UART IDs to subsystems; the BLE manager coordinates scan/GATT/protocol/state; the ViewModel coordinates board state, UI state, and HTTP artwork. | [Mediator](https://refactoring.guru/design-patterns/mediator) |
| **Model–View–ViewModel (MVVM)** — UI architecture | **Android:** Activities and adapters form the view; [`MainViewModel`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/viewmodel/MainViewModel.kt) holds observable UI state; protocol/model/data objects provide the model/input layer. | Activities collect `StateFlow` values from one shared ViewModel and issue user-intent methods. BLE/model details are not normally parsed directly by Activities. This is a pragmatic single-ViewModel MVVM arrangement, not a strict purity boundary. | [Android UI layer and state holders](https://developer.android.com/topic/architecture/ui-layer) |
| **Repository** — data-layer architecture | **Android:** [`MusicBrainzRepository`](../../android/TinyRemote/app/src/main/kotlin/com/tinycb/remote/musicbrainz/MusicBrainzRepository.kt). | The repository combines raw MusicBrainz API responses, disambiguation, parsing, and enrichment, exposing domain-level artist/release-group results to the ViewModel/UI layer. | [Android data layer and repositories](https://developer.android.com/topic/architecture/data-layer) |
| **Gateway** — enterprise integration pattern | **C++:** [`UartTransport`](../../lib/hal/uart/serial.hpp) and [`BleServer`](../../lib/ble/BleServer.hpp) are gateways to hardware stacks; **Python:** [`mpd_client.py`](../../scripts/rpi/home/antho/mpd_client.py), [`panel_control.py`](../../scripts/rpi/home/antho/panel_control.py), and [`uart_writer_client.py`](../../scripts/rpi/home/antho/uart_writer_client.py); **Android/Bluetooth:** `BoardBleManager`, `MusicBrainzApiClient`, and HTTP fetchers. | Specialized socket, command-line, WebSocket/CDP, UART/GPIO, and Android Bluetooth APIs are encapsulated behind application-oriented operations. | [Gateway](https://martinfowler.com/eaaCatalog/gateway.html) |
| **Registry / lookup table** — enterprise/configuration pattern | **C++:** [`ControlBoardActionRegistry`](../../lib/app/ControlBoardActionRegistry.cpp), command route table, toggle mapping table, and protocol encoder/decoder tables; **Python:** `COMMAND_HANDLERS`; **Android:** `ButtonCatalog`, BLE UUID definitions, and `BleProtocol` constants. | Registration data is the source of truth for mapping buttons, commands, routes, protocol types, and BLE characteristics to implementations. Adding an entry avoids adding a broad condition chain in multiple consumers. | [Registry](https://martinfowler.com/eaaCatalog/registry.html) |
| **Producer–Consumer / Queue-Based Load Leveling** — concurrency pattern | **C++:** `ButtonEventQueue`, `UartRxPump`, the status LED queue, and BLE notification paths; **Python:** `uart5_listener` queues writes through the Unix-socket UART writer and `playback_commands` coalesces rotary events behind a timer; **Android/Bluetooth:** notification-enable and initial-read queues in `BoardBleManager`. | A producer records work without directly running the long-lived consumer operation. A worker task/thread/callback drains events serially, which prevents ISR or GATT callback work from performing an entire downstream operation inline. | [Producer-consumer](https://learn.microsoft.com/en-us/dotnet/standard/parallel-programming/how-to-implement-a-producer-consumer-dataflow-pattern) |
| **Dependency Injection** — architectural technique | **C++:** constructors for `ActionProcessor`, `PowerStateTransitionHandler`, `ActionUartDispatcher`, and `ControlBoardInputDispatcher`; callback injection in bootstrap methods; **Android:** `MainViewModel` obtains the shared BLE manager through a holder and UI event callbacks are passed into adapters. | Collaborators and callbacks are supplied at construction or wiring time where practical, allowing host tests and decoupling from concrete sinks. Hardware singletons and some globals remain, so DI is partial rather than enforced framework-wide. | [Dependency injection](https://developer.android.com/training/dependency-injection) |
| **Context Object / parameter bundle** — architectural idiom | **C++:** [`ActionContext`](../../lib/app/ActionContext.hpp). | Concrete command execution receives a single context containing the services and runtime state needed by an action, avoiding long `execute()` signatures and repeated global lookups. | [Dependency injection](https://developer.android.com/training/dependency-injection) |
| **Data Transfer Object / value object carrier** — enterprise data pattern | **C++:** [`UartMessage`](../../lib/protocol/uartProtocol.hpp), [`ButtonEvent`](../../lib/app/ButtonEvent.hpp), and [`SystemState`](../../lib/app/SystemState.hpp); **Python:** packet byte sequences and decoded parameter lists in `protocol.py` / `uart5_listener.py`; **Android:** `BoardStatus`, `LibraryEntry`, `ButtonDef`, `GridItem`, BLE command byte arrays, and `PlaylistOpResult`. | DTO-like values carry serialized or cross-component state without owning transport behavior. They define the boundary shape between tasks, processes, and devices. | [Data Transfer Object](https://martinfowler.com/eaaCatalog/dataTransferObject.html) |
| **RAII / deterministic resource ownership** — C++ language idiom | **C++:** `ButtonEventQueue` owns its FreeRTOS queue/task and cleans them in `stop()`/its destructor; smart pointers own action/process components; transport and relay lifetimes are centralized; **Python:** `try/finally` closes serial and GPIO resources in service entry points. | Resource lifetime is tied to an owning scope/object. Destructors and cleanup blocks release queues, tasks, sockets, UART, and GPIO state. Python cleanup is explicit rather than C++ RAII. | [C++ RAII](https://en.cppreference.com/w/cpp/language/raii) |
| **Composition Root / bootstrap wiring** — architectural pattern | **C++:** [`main.cpp`](../../src/main.cpp), [`ControlBoard::init`](../../lib/app/ControlBoard.cpp), and [`ControlBoardBootstrap`](../../lib/app/ControlBoardBootstrap.cpp); **Android:** application activities obtain the shared graph through `BoardBleManagerHolder` and `MainViewModel`. | Application composition is concentrated near startup: concrete transports, relays, callbacks, processors, and dispatchers are wired there. Most business components receive interfaces/references rather than constructing the full object graph. | [Composition Root](https://blog.ploeh.dk/2011/07/28/CompositionRoot/) |

### Current injectable firmware boundaries

The firmware keeps concrete ESP-IDF resources in production while exposing narrow
interfaces at command and power-handler boundaries:

- `IUartCommandSink` receives command/message writes; action execution and power
  sequencing do not depend on the concrete UART singleton.
- `IRelayController` contains only relay and DAC operations used by handlers.
- `IRpiBootLifecycle` exposes only boot and shutdown waits.
- `IUInt8Storage` is injected into `RelayController` for deterministic DAC-state
  tests; `NvsStorage` remains the production implementation.
- `ITaskDelay` is optionally injected into `RelayController`; production falls
  back to `vTaskDelay`.
- `IMonitorBrightnessController` is the action-facing brightness interface.

`ControlBoardActionRegistry::validateRegistrationTable()` runs before hardware
startup and again before population. It rejects missing/duplicate button IDs and
unroutable commands. `scripts/validate_protocol_ids.py`, registered with the
host CTest suite, checks C++ command IDs against the Python and Android mirrors.

## Cross-language application of the patterns

### C++ firmware

The firmware's main shape is:

1. `ControlBoard` is the composition root and facade for startup.
2. Button/rotary callbacks enqueue events.
3. The dispatcher selects a strategy-like `IActionSource`.
4. `createAction()` produces a Command object.
5. `ActionProcessor` mediates execution and builds the action context.
6. Concrete commands delegate to relay, power, UART, system, or brightness services.
7. State, queues, callbacks, and hardware gateways keep asynchronous details away
   from command classes.

The most important change point is the registration/policy layer: add new
button behavior in `ControlBoardActionRegistry` and new command classification
in `ActionCommandRoutingPolicy`, rather than adding unrelated conditions to
`ControlBoard`.

### Python Raspberry Pi services

Python uses functions and module identity rather than large class hierarchies:

- `uart5_listener.py` is a command registry and mediator.
- Handler functions implement command operations.
- `protocol.py` and `mpd_client.py` are protocol/external-system gateways.
- `make_select_panel_handler()` is a closure-based factory.
- Module-level `_state` instances act as process-wide state holders.
- The listener-to-heartbeat UART writer socket and the heartbeat sender's
  thread/lock implement a producer-consumer boundary around the exclusively
  owned serial and GPIO resource.

When adding a Python command, register a handler in the command table and keep
MPD/moOde/CDP access inside the relevant gateway or handler module. Avoid
putting Android or ESP32 transport details into playback/library logic.

### ESP32 BLE and Android client

The Bluetooth path intentionally combines several patterns:

- `BleServer` is the firmware-side BLE facade over NimBLE.
- `BoardBleManager` remains the Android-side BLE orchestration facade and
  protocol/state mediator. `BleGattClient` coordinates GATT callbacks while
  `BleScanner`, `GattSession`, and `GattOperationQueue` own scanning, active
  connection state, and serialized GATT operations respectively.
- BLE GATT notifications and Android `StateFlow` expose observer-style updates.
- `ConnectionState` and its manager encode a connection state machine.
- `BleProtocol`, models, and binary buffers are DTO/translation boundaries.
- `BoardBleManagerHolder` makes the connection singleton application-wide.
- `MainViewModel` and Activities implement a pragmatic MVVM architecture.
- `RecyclerView` adapters map models to reusable views.

The command path remains explicit:

`Activity -> MainViewModel -> BoardBleManager -> BLE GATT -> BleServer -> ActionProcessor`

The state path is reactive:

`UART/Pi state -> SystemState -> BleServer notification -> BoardBleManager -> StateFlow -> ViewModel/UI`

## Pattern boundaries and cautions

- **Facade is not automatic good design.** `UartTransport` and `BoardBleManager`
  are useful boundaries, but they should keep transport-specific behavior
  there and avoid absorbing unrelated business rules.
- **Singletons are used for shared hardware/connection identity.** Inject
  interfaces around them when adding logic that needs host-side testing.
- **The firmware power state machine is not the textbook State pattern.**
  It is a finite-state machine with centralized transitions. Calling it a
  state pattern is accurate at the behavior level, but not at the class-shape
  level.
- **The Python command table is Command-style dispatch, not a hierarchy of
  command objects.** It favors Python callables over one class per command.
- **Android adapters are the Android framework's UI Adapter pattern.** They
  are related to, but not identical in role to, the C++ adapter that hides a
  concrete UART sink behind an interface.
- **Registry tables and composition code are configuration/architecture
  patterns.** They are important extension points even though they are not
  GoF patterns.

## Maintenance checklist

When changing behavior, update this guide if the change:

- introduces a new command source or command-execution abstraction;
- adds a new asynchronous queue, task, callback, or reactive state stream;
- creates or replaces a facade/gateway for UART, BLE, MPD, CDP, or HTTP;
- changes ownership of the UART transport, relays, BLE manager, or shared
  state;
- introduces a new application state and transition;
- changes how the Android ViewModel or repositories expose UI data; or
- moves the point where the system's concrete object graph is composed.

