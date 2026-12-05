# tcn-recast-provider Specification

## Purpose
Provide FTcnRecastNavProvider implementing ITcnStaticNavProvider via public UE NavigationSystem projection APIs to pre-cache O(1) static blockage masks and single-layer 2.5D surface heights with localized bounds refresh and missing-NavMesh fallback.

## Requirements

### Requirement: RecastNavMesh 2.5D Static Projection and Height Caching
`FTcnRecastNavProvider` SHALL implement `ITcnStaticNavProvider` using only public `NavigationSystem` APIs (`UNavigationSystemV1::ProjectPointToNavigation`) to pre-cache per-cell `StaticBlockedMask` and single-layer 2.5D `SurfaceHeightZ` across the configured grid and `BoardOrigin`, with zero `DetourCrowd` or private Detour header dependencies.

#### Scenario: O(1) runtime lookup from cached Recast projection
- **WHEN** `FTcnRecastNavProvider` initializes against a `UWorld` containing a baked `ARecastNavMesh`
- **THEN** each fine grid cell center SHALL be projected onto the navmesh to cache walkability and surface height Z, and runtime `IsStaticBlockedCell` and `SampleSurfaceHeightZ` queries SHALL run in O(1) time without calling engine pathfinding

### Requirement: Localized Bounds Refresh
`FTcnRecastNavProvider` SHALL support `RefreshBounds(const FBox& WorldBounds)` to re-project only the fine grid cells overlapping the dirty world box and report the affected grid rectangle for incremental `FTcnPathMap` pyramid updates.

#### Scenario: Incremental static obstacle update
- **WHEN** a static level obstacle changes within a bounded region and `RefreshBounds` is invoked
- **THEN** only cells intersecting `WorldBounds` SHALL be re-projected and updated in the cached mask and height array

### Requirement: Graceful Fallback When NavMesh Is Unavailable
`FTcnRecastNavProvider` SHALL degrade safely when `UWorld` has no valid `UNavigationSystemV1` or no baked `ARecastNavMesh`.

#### Scenario: Missing NavMesh fallback
- **WHEN** `FTcnRecastNavProvider` initializes in a world without a baked `ARecastNavMesh`
- **THEN** it SHALL log a warning to `LogTireflyCombatNavigation`, initialize all cells as passable at `BoardOriginZ`, and NEVER crash or block world creation
