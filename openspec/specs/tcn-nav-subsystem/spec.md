# tcn-nav-subsystem Specification

## Purpose
Provide UTcnNavSubsystem and UTcnNavSyncComponent as the UE world runtime shell managing default/multi-world lifecycles, BoardOrigin world-coordinate translation, fixed 30Hz stepping, render interpolation, and Blueprint/SoloAS delegates.

## Requirements

### Requirement: Default Single-World and Multi-World Lifecycle Management
`UTcnNavSubsystem` (`UTickableWorldSubsystem`) SHALL automatically provision one default navigation world per `UWorld` accessible via `GetDefaultWorldHandle()`, while supporting explicit `CreateNavWorld`, `DestroyNavWorld`, and `ResetNavWorld` for isolated multi-world instances.

#### Scenario: Default world zero-boilerplate access
- **WHEN** a caller invokes `UTcnNavSubsystem` APIs with `GetDefaultWorldHandle()` or an invalid/default handle
- **THEN** the subsystem SHALL route the operation to the default navigation world of that `UWorld`

#### Scenario: Multi-world isolation
- **WHEN** two separate navigation worlds are created via `CreateNavWorld` with distinct `BoardOrigin` offsets and tuning parameters
- **THEN** unit handles, dynamic walls, tuning overrides, and `ResetNavWorld` operations on one world SHALL NOT affect the other world, and handles from world A SHALL be rejected by world B

### Requirement: Boundary BoardOrigin Coordinate Translation
`UTcnNavSubsystem` SHALL translate UE world coordinates to kernel-local `(0..GridWidth*CellSize, 0..GridHeight*CellSize)` coordinates at the subsystem boundary using each world's `BoardOrigin (X, Y)`, and translate interpolated output poses back to UE world space with `Z = SampledSurfaceHeightZ + ForcedMotionArcZ`.

#### Scenario: Non-zero board origin symmetry
- **WHEN** a navigation world is initialized with a non-zero `BoardOrigin` (e.g., `(10000, -5000, 250)`) and a unit is registered and ordered to move in UE world coordinates
- **THEN** the kernel SHALL operate in local coordinates and `GetUnitInterpolatedPose` SHALL return UE world coordinates offset accurately by `BoardOrigin` and surface height

### Requirement: Fixed 30Hz Simulation Stepping and Render-Frame Interpolation
`UTcnNavSubsystem` SHALL accumulate frame `DeltaTime` clamped to at most `0.1s`, advance each active unpaused world in fixed `1/30 s` steps, and expose smooth linear position and shortest-arc Yaw interpolation via `GetUnitInterpolatedPose` and `BatchGetInterpolatedPoses`.

#### Scenario: Smooth sub-step pose interpolation
- **WHEN** `Tick` advances with a fractional accumulator `Alpha = Accumulator / LogicDt` between two 30Hz logic frames
- **THEN** `GetUnitInterpolatedPose` SHALL return positions linearly interpolated between previous and current logic poses and Yaw interpolated along the shortest angular arc, while newly registered or teleported units SHALL snap without interpolation smear

### Requirement: Runtime Tuning Override Preserving Active Retreat Review
`UTcnNavSubsystem` SHALL expose `ApplyTuningOverride` and `ApplyTuningDataAsset` to update navigation thresholds at runtime without resetting any active retreat-review timer (`ReviewSince`).

#### Scenario: Mid-review parameter hot-tuning
- **WHEN** a unit is actively waiting inside retreat review and `ApplyTuningOverride` modifies `MinWait` or `MaxWait`
- **THEN** the new threshold SHALL take effect immediately while preserving the unit's existing elapsed wait time (`ReviewSince`)

### Requirement: Native Dynamic Multicast Delegates Without Reentrancy Hazards
`UTcnNavSubsystem` SHALL expose `DECLARE_DYNAMIC_MULTICAST_DELEGATE_*` events (`OnUnitReviewStateChanged`, `OnForcedMotionFinished`, `OnDynamicWallUnitsDisplaced`) dispatched only after each `StepFixedFrame()` completes, without depending on `GameplayMessageRouter` or preset `GameplayTag` taxonomies.

#### Scenario: Safe callback mutation during event dispatch
- **WHEN** a listener bound to `OnForcedMotionFinished` or `OnDynamicWallUnitsDisplaced` calls `UnregisterUnit` or `SetUnitTarget` inside the callback
- **THEN** the subsystem SHALL handle the mutation safely without invalidating active simulation iterators

### Requirement: Optional Actor Pose Sync Component
The plugin SHALL provide `UTcnNavSyncComponent` (`UActorComponent`) allowing any `AActor` to bind a `(WorldHandle, UnitHandle)` and automatically sync its world location and Yaw from `UTcnNavSubsystem` without requiring `UCharacterMovementComponent`.

#### Scenario: Actor sync and automatic cleanup
- **WHEN** an `AActor` with `UTcnNavSyncComponent` is bound to a valid unit handle and ticks in PIE
- **THEN** the component SHALL update the owner's interpolated location and Yaw each frame and, if `bAutoUnregisterOnEndPlay` is enabled, unregister the handle on `EndPlay`
