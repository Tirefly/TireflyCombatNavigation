# tcn-kernel-benchmark Specification

## Purpose
Provide pure C++ 6-scenario 3600-frame UE AutomationTest regression benchmarks in TireflyCombatNavigationDebug enforcing safety and behavioral redlines for the core navigation kernel.

## Requirements

### Requirement: Six-Scenario 3600-Frame Pure Kernel AutomationTest Suite
`TireflyCombatNavigationDebug` SHALL provide UE `AutomationTest` cases (`TcnKernelBenchmarkTests`) porting all six scenarios from `presets.js` (`dense32v32`, `standard`, `symmetricBypass`, `deadlockEscape`, `corridor`, `wedge`) as pure C++ data with zero asset dependencies, driven by a test-only combat harness for 3600 logic frames each.

#### Scenario: Global safety redlines hold across all six scenarios
- **WHEN** each of the 6 benchmark scenarios executes 3600 logic frames at 30Hz
- **THEN** `WallOverlap == 0`, `GhostCount == 0`, `NaNErr == 0`, and `LandingAdjustments` SHALL be 0 under normal runs

#### Scenario: Scenario-specific behavioral invariants pass
- **WHEN** `dense32v32`, `symmetricBypass`, and `deadlockEscape` execute 3600 logic frames
- **THEN** `dense32v32` SHALL have 0 frame-1 mid-row false bypasses, `symmetricBypass` SHALL have 0 `BypassSide` flips during bypass commitment, and `deadlockEscape` SHALL trigger escape retargeting without deadlock
