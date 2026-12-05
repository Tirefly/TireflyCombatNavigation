# tcn-demo-debug-overlay Specification

## Purpose
Provide 4 independently toggleable 3D navigation debug overlays directly inside TireflyCombatNavigationDemo via read-only UTcnNavSubsystem::FindNavWorldNative access without depending on TireflyCombatNavigationDebug.

## Requirements

### Requirement: Self-Contained Demo Debug Overlays Independent of DeveloperTool
`ATcnDemoArenaActor` SHALL provide 4 independently toggleable visualization overlays controlled from the Demo sidebar—Local A* Bypass Paths (default ON), Retreat Review Lock Axis (default ON), 32-unit Dynamic Footprint Cells (default OFF), and Priority Separation Force Vectors (default OFF)—by reading `UTcnNavSubsystem::FindNavWorldNative` directly without depending on `TireflyCombatNavigationDebug`.

#### Scenario: Toggling debug overlays updates 3D viewport immediately
- **WHEN** the user toggles any of the 4 debug checkboxes in the Demo sidebar during PIE
- **THEN** the corresponding 3D overlay (local A* polylines colored by bypassing/team, cyan/purple/orange review axis vectors, 32-unit dynamic occupancy tiles colored by stationary/team, or magenta separation force vectors) immediately appears or disappears in the viewport.

#### Scenario: Shipping-compatible module isolation
- **WHEN** `TireflyCombatNavigationDemo` is compiled for any target configuration
- **THEN** its `Build.cs` and source files contain zero references to `TireflyCombatNavigationDebug`.
