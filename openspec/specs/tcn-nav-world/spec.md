# tcn-nav-world Specification

## Purpose
Provide the actor-independent, host-vocabulary-free FTcnNavWorld pure C++ simulation kernel with generational handles, deterministic 30Hz stepping, same-lane yielding, retreat-review state machine, forced motion, and geometry-only retarget arbitration.

## Requirements

### Requirement: Pure Struct Storage, Generational Handles, and Zero Host Vocabulary
`FTcnNavWorld` SHALL store units in a compact `TArray<FTcnUnitRecord>` with FreeList reuse and generational handles (`FTcnUnitHandle`, `FTcnDynamicWallHandle`), SHALL NOT depend on `AActor` or `UCharacterMovementComponent`, and SHALL contain zero host gameplay vocabulary (no team, archetype, HP, mana, skill, or aggro identifiers), using `uint32 CooperationGroupId` (0 = none) for cooperative navigation behaviors.

#### Scenario: Stale handle rejection after unregistration
- **WHEN** a unit is unregistered and its slot is reused by a newly registered unit
- **THEN** the previous `FTcnUnitHandle` SHALL fail validation and all queries or commands using it SHALL be safely rejected

#### Scenario: Airborne death leaves zero ghost footprint
- **WHEN** a unit is unregistered while executing a forced motion with a pre-reserved landing footprint
- **THEN** `FTcnNavWorld` SHALL immediately remove its footprint from `FTcnPathMap` and clear its forced motion state so `GhostCount` remains 0

### Requirement: Deterministic 30Hz Six-Phase Simulation Loop
`FTcnNavWorld` SHALL advance simulation at fixed `LOGIC_HZ = 30` (`dt = 1/30 s`) using a deterministic 32-bit xorshift PRNG (`FTcnDeterministicRng`) for per-frame active unit shuffling, pre-write initial advance velocity (`Vx/Vy` and `TargetFacing`) on `IssueGroupOrder`, enforce zero-speed gating (`MoveSpeed <= 0` never moves), and execute turn interpolation (16-tier `TurnTable`), alternating odd/even frame priority separation (5-tier `SepTable`), and remaining-distance waypoint consumption.

#### Scenario: First-frame dense formation advance without false bypass
- **WHEN** `IssueGroupOrder` issues an advance order to a dense multi-row formation with matching `CooperationGroupId`
- **THEN** every unit immediately receives initial forward velocity before the first shuffled tick so rear-row units updated earlier in the frame SHALL NOT misclassify front-row cooperators as stationary obstacles

#### Scenario: Same-seed bit-identical determinism
- **WHEN** two independent `FTcnNavWorld` instances run the same scenario with the same PRNG seed for 3600 ticks
- **THEN** final unit positions, velocities, facings, and diagnostic counters SHALL be identical

### Requirement: Same-Lane Dynamic/Static Yielding and Retreat-Review State Machine
`FTcnNavWorld` SHALL filter sweep blockers by forward lane geometry (`fwdProj > colSum * 0.25 && latDist < colSum * 0.62`), match front cooperator speed without exponential decay for same-direction cooperators, ignore side-by-side cooperators, apply 4/20-frame priority yielding for cross-traffic, and gate retreating paths (detected across the first `min(4, len)` waypoints) through the `[MinWait, MaxWait]` retreat-review state machine.

#### Scenario: Early exit and net forward progress clear stale localPath
- **WHEN** a unit in retreat review detects an open forward lane OR enters a non-recent cell with net forward progress `>= 0.9 * CellSize` along its locked `FwdVec`
- **THEN** `FTcnNavWorld` SHALL clear `LocalPath` and `bIsBypassing` so the unit does not reverse toward stale waypoints on the next frame

#### Scenario: Runtime tuning override preserves active review timer
- **WHEN** `ApplyTuningOverride` updates `MinWait` or `MaxWait` while a unit is in active retreat review
- **THEN** the new thresholds SHALL take effect immediately while `ReviewSince` SHALL NOT be reset

### Requirement: Inverted-Strategy Geometric Target Arbitration
`FTcnNavWorld::EvaluateRetargetCandidates` SHALL accept a host-supplied list of legal candidate `FTcnUnitHandle`s and arbitrate in three deterministic stages: (1) strict edge-to-edge attack range retention/preemption (`CenterDist <= AttackRange + (SelfCol + CandCol) * 0.5`), (2) throttled (`RetargetInterval`) forward/lateral no-retreat reachable retargeting, and (3) independently throttled (`EscapeRetargetInterval`) unconstrained escape retargeting once retreat review reaches allowed state.

#### Scenario: Target switch clears stale navigation caches
- **WHEN** `SetUnitTarget` changes or clears a unit target
- **THEN** `FTcnNavWorld` SHALL clear `MacroPath`, `LocalPath`, `bIsBypassing`, and `BypassSide` while preserving active retreat review timing

#### Scenario: Independent escape throttle avoids starvation
- **WHEN** a unit is pocket-blocked until `MaxWait` expires while forward retarget scans keep failing
- **THEN** Stage 3 escape retargeting SHALL fire on its independent `EscapeRetargetAt` timer and select an unconstrained reachable candidate

### Requirement: Forced Motion Landing Reservation and Dynamic Wall Conflict Resolution
`FTcnNavWorld` SHALL reserve the destination footprint immediately upon `BeginForcedMotion` (knockback with 16-unit ray step wall clamping + spiral free-spot search, leap-behind with ±25°/±50° offset probing, or wall push), verify landing with fallback adjustment counting (`LandingAdjustments`), and on `AddDynamicWall` smoothly push overlapped ground units (`0.14s` `WallPush`), re-project airborne landing spots inside the wall, and invalidate paths intersecting the wall AABB padded by 1 cell.

#### Scenario: Concurrent knockback and leap avoid landing collision
- **WHEN** two units begin forced motion in the same frame toward overlapping landing areas
- **THEN** the second landing search SHALL check the first unit's reserved `(EndX, EndY)` so both receive distinct valid landing spots with `LandingAdjustments == 0` under normal conditions

#### Scenario: Dynamic wall spawn smoothly displaces overlapped units without wall overlap
- **WHEN** `AddDynamicWall` spawns an OBB wall over existing units
- **THEN** overlapped ground units SHALL enter `0.14s` `WallPush` toward the nearest valid side (using `CooperationGroupId` tie-break at centerline), and non-forced-motion units SHALL maintain `WallOverlap == 0`
