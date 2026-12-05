# tcn-pathmap Specification

## Purpose
Provide the fine-grid 2.5D spatial occupancy map with 4-tier discrete unit footprints, reference-counted static/dynamic OBB walls, local 3-level static pyramid refresh, and the pluggable ITcnStaticNavProvider interface.

## Requirements

### Requirement: Fine Grid and Four-Tier Discrete Footprint
The path map SHALL partition the 2.5D combat plane into `CellSize` (default 32.0) fine cells and map continuous collision radii into four discrete tiers (Tier 0: `< 0.5`, Tier 1: `[0.5, 1.0)`, Tier 2: `[1.0, 1.5)`, Tier 3: `>= 1.5` cells) for dynamic footprint insertion, removal, sweep queries, and near-target checks.

#### Scenario: Four-tier footprint rect calculation
- **WHEN** units with collision radii 12, 31, 32, and 48 are inserted into `FTcnPathMap` with `CellSize = 32`
- **THEN** Tier 0 occupies 1x1, Tier 1 uses `0.45 * Radius` half-extent bounds (1x1 or boundary-straddling 2x2), Tier 2 occupies 2x2, and Tier 3 occupies 3x3

#### Scenario: RAII IgnoreCount guard and QueryStamp deduplication
- **WHEN** a dynamic sweep or local A* query runs with `IgnoreCount > 0` on self and target footprints
- **THEN** cells containing only ignored footprints SHALL NOT report dynamic blockage, and multi-cell blockers SHALL be returned at most once per `QueryStamp`

### Requirement: Reference-Counted Dynamic Walls and Local Pyramid Refresh
The path map SHALL maintain a per-cell `uint16` `StaticRefCount` shared by static terrain obstacles and dynamic OBB walls, conservatively rasterize rotated OBB walls with `padL = halfL + 0.25 * CellSize` and `padT = halfT + 0.32 * CellSize`, and locally refresh only the affected 3-level 2x2 static pyramid bounds via `StampPyramidRect`.

#### Scenario: Overlapping wall removal preserves remaining static blockage
- **WHEN** a dynamic wall overlaps a static obstacle or a second dynamic wall and the first dynamic wall is removed
- **THEN** `StaticRefCount` decrements on covered cells and `StaticMask` SHALL remain blocked on every cell where `StaticRefCount > 0`, clearing only cells whose count reaches 0

#### Scenario: Local 3-level pyramid update
- **WHEN** a dynamic wall is added or removed
- **THEN** `FTcnPathMap` SHALL refresh only pyramid Levels 0–2 covering the wall bounding rectangle with 2-bit states (0=free, 1=partial, 2=full blocked) without rebuilding unrelated map regions

### Requirement: Pluggable Static Navigation Provider (2.5D)
The kernel SHALL obtain static map dimensions, initial static obstacle masks, and per-cell 2.5D `SurfaceHeightZ` through `ITcnStaticNavProvider`, with `FTcnGridNavProvider` providing a pure-grid implementation in Phase 1 without depending on `ARecastNavMesh` or `DetourCrowd`.

#### Scenario: Grid provider initializes flat 2.5D arena with rectangular obstacles
- **WHEN** `FTcnNavWorld` initializes with `FTcnGridNavProvider` configured with arena bounds, `BoardOriginZ`, and static rectangles
- **THEN** static cells inside the rectangles SHALL have `StaticRefCount >= 1`, pyramid Levels 0–2 SHALL reflect those obstacles, and `SampleSurfaceHeightZ` SHALL return `BoardOriginZ`
