# tcn-demo-arena Specification

## Purpose
Provide a self-contained, zero-asset, host-decoupled 3D procedural combat arena in TireflyCombatNavigationDemo reproducing all 6 WebDemo benchmark scenarios and three-archetype combat/skill rules via public UTcnNavSubsystem APIs.

## Requirements

### Requirement: Six Benchmark Preset Scenarios Parity
The Demo module SHALL provide a pure C++ scenario factory (`FTcnDemoScenarioFactory`) that reproduces all 6 WebDemo benchmark presets (`dense32v32`, `standard`, `symmetricBypass`, `deadlockEscape`, `corridor`, `wedge`) with identical static obstacle cell coordinates, team assignments, archetypes, and initial spawn coordinates.

#### Scenario: Switching preset resets battlefield to exact WebDemo layout
- **WHEN** the user selects any of the 6 presets and clicks Load in the Demo HUD
- **THEN** `ATcnDemoArenaActor` clears existing units, projectiles, and dynamic walls, rebuilds static obstacles matching `presets.js`, spawns the exact team units, saves the setup layout snapshot, and enters `Setup` mode.

### Requirement: Host-Decoupled Three-Archetype Combat and Skill Rules
The Demo combat driver (`FTcnDemoCombatRules`) SHALL implement team combat, HP/MP, projectile attacks, and full-mana (100 MP) skills exclusively by invoking public `UTcnNavSubsystem` APIs without introducing any host gameplay concepts into `TireflyCombatNavigation` core module.

#### Scenario: Full-mana archetype skills trigger TCN navigation primitives
- **WHEN** a Tank, Melee, or Ranged unit reaches 100 MP during `Running` mode
- **THEN** Tank knocks back frontal cone (±60°, range 160) enemies by 300 units via `BeginForcedMotion(Knockback)`, Melee leaps behind an eligible enemy via `QueryBehindLandingSpot` and `BeginForcedMotion(LeapBehind)`, and Ranged spawns a 200×50 dynamic wall at 50% attack range ahead for 8 seconds via `AddDynamicWall`.

#### Scenario: Setup layout reset restores modified formation
- **WHEN** the user repositions, adds, or deletes units in `Setup` mode, runs the simulation, and clicks Reset
- **THEN** the arena restores the last saved setup layout (obstacles and unit positions) with full HP/zero MP and returns to `Setup` mode.

### Requirement: Zero-Asset Procedural 3D Rendering and Standalone Execution
`ATcnDemoArenaActor` SHALL render the 2560×2048 arena floor, static obstacles, differentiated Tank/Melee/Ranged unit meshes, status rings (base collision, green selection, orange stationary attack, cyan retreat review), dynamic energy walls with rise/fade animations, projectiles, and skill effects using only UE built-in `BasicShapes` and procedural materials, with zero external art or SoloAS dependencies, and MUST work both in `L_TcnDemo` and when dragged into any empty level.

#### Scenario: Dropping ATcnDemoArenaActor into an empty level
- **WHEN** a developer drags `ATcnDemoArenaActor` into an empty level and starts PIE
- **THEN** the arena initializes a default `dense32v32` battlefield using procedural `BasicShapes` and mounts the Demo HUD without requiring any external `.uasset` or SoloAS script.
