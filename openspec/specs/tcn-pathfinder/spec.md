# tcn-pathfinder Specification

## Purpose
Provide deterministic macro static pyramid pathfinding and budgeted local 8-directional fixed-point dynamic A* with corner-cutting prevention, bypass commitment, and no-retreat pruning.

## Requirements

### Requirement: Macro Static Pyramid Pathfinding
`FTcnPathfinder` SHALL compute long-distance macro paths on static pyramid Layer 0 using `int32` octile costs (15 orthogonal, 21 diagonal) and 3-bit corner-cutting masks while completely ignoring dynamic unit footprints, followed by collinear waypoint simplification.

#### Scenario: Open arena fast path
- **WHEN** `FindMacroPath` is invoked on a map with no static obstacles and no active dynamic walls
- **THEN** it SHALL return the direct goal waypoint without running coarse-grid expansion

#### Scenario: Static obstacle bypass
- **WHEN** a static obstacle or dynamic wall blocks the direct line between start and goal
- **THEN** `FindMacroPath` SHALL route around blocked Layer 0 cells without diagonal corner-cutting and return simplified world waypoints

### Requirement: Local 8-Directional Fixed-Point Dynamic A*
`FTcnPathfinder` SHALL execute local dynamic A* using preallocated `int32` buffers and binary min-heap with fixed-point step costs (15/21), 3-bit corner-cutting prevention (`0x83`, `0x0E`, `0x38`, `0xE0`), 1-cell static wall safety margin for `Tier >= 1`, `bypassSide` penalty (+5) and tie bias (-2), configurable `BackPenalty` (triggered when `stepFwd < RetreatDotThreshold`), `RevisitPenalty` on `RecentCells[8]`, and per-frame budget with best-H partial path fallback.

#### Scenario: Corridor no-retreat constraint prevents U-turn smuggling
- **WHEN** `FindLocalPath` runs with `bForbidRetreat = true` and a fixed forward axis `ForwardVec`
- **THEN** the first step from start with `stepFwd < RetreatDotThreshold` SHALL be rejected AND any expanded node with `relFwd < -0.5` cells behind the start along `ForwardVec` SHALL be pruned

#### Scenario: Budget exhaustion returns partial path to closest heuristic cell
- **WHEN** local A* expands `Budget` nodes without reaching the goal
- **THEN** it SHALL backtrack from the expanded node with minimum octile `h`, mark the result as `bPartial = true`, and trim initial waypoints within 20 units of the unit position
