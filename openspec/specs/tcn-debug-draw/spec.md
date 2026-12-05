# tcn-debug-draw Specification

## Purpose
Provide DeveloperTool-only PIE 3D debug visualization overlays and Phase 2 subsystem/Recast automation verification in TireflyCombatNavigationDebug with zero Shipping build overhead.

## Requirements

### Requirement: DeveloperTool PIE 3D Debug Visualization
`TireflyCombatNavigationDebug` SHALL provide `UTcnDebugDrawSubsystem` (stripped in Shipping builds) capable of rendering live 3D debug overlays for active navigation worlds in PIE, aligned to each world's `BoardOrigin` and 2.5D `SurfaceHeightZ`.

#### Scenario: Toggleable debug layers via CVar and options
- **WHEN** debug drawing is enabled via `tcn.Debug.*` console variables or `FTcnDebugDrawOptions`
- **THEN** the subsystem SHALL independently draw enabled layers: unit fine-grid footprints, static/dynamic OBB walls with reference-counted bounds, 3-level static pyramid overlays, cyan retreat-review rings with locked forward axes, forced-motion reserved landing markers, and `bypassSide` / local-macro path polylines

#### Scenario: Zero overhead when disabled or in Shipping
- **WHEN** all debug draw toggles are disabled in PIE or the project is packaged in Shipping configuration
- **THEN** debug drawing SHALL perform no per-unit or per-cell iteration in PIE and the `TireflyCombatNavigationDebug` module SHALL be excluded from Shipping builds

### Requirement: Phase 2 Subsystem and Recast Automation Verification
`TireflyCombatNavigationDebug` SHALL include automated tests verifying Phase 2 reflection-layer behavior alongside Phase 1 kernel regression tests, while reserving visual PIE drawing and live RecastNavMesh checks for Editor PIE verification.

#### Scenario: Phase 2 automated invariant suite
- **WHEN** the Phase 2 AutomationTest suite executes
- **THEN** it SHALL verify multi-world isolation, 30Hz accumulator and render interpolation, `BoardOrigin` translation symmetry, tuning override preserving `ReviewSince`, post-step delegate dispatch safety, and `FTcnRecastNavProvider` missing-NavMesh fallback
