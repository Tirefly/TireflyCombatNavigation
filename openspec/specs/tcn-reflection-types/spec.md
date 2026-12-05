# tcn-reflection-types Specification

## Purpose
Expose TireflyCombatNavigation handles, enums, tuning parameters, requests, snapshots, and diagnostics as Blueprint and SoloAS UE 5.9 compatible USTRUCT/UENUM types plus UTcnNavTuningDataAsset.

## Requirements

### Requirement: In-Place Reflected Handles and Navigation Types
The `TireflyCombatNavigation` module SHALL expose its handles (`FTcnNavWorldHandle`, `FTcnUnitHandle`, `FTcnDynamicWallHandle`), navigation enums (`ETcnOrderType`, `ETcnForcedMotionKind`, `ETcnRetargetStage`), and request/config/snapshot/diagnostics structs as Blueprint and SoloAS compatible `USTRUCT(BlueprintType)` / `UENUM(BlueprintType)` types in place without duplicating mirror DTOs or introducing host domain vocabulary.

#### Scenario: Blueprint and SoloAS value-type handle safety
- **WHEN** a Blueprint or SoloAS script holds a `FTcnUnitHandle` or `FTcnDynamicWallHandle` returned by `UTcnNavSubsystem`
- **THEN** the handle SHALL be a value-type `USTRUCT(BlueprintType)` with generational safety, SHALL NOT expose raw pointers or mutable internal slot indices to Blueprint, and SHALL provide validity and equality checks via `UTcnBlueprintLibrary`

#### Scenario: Reflection-compatible integer fields and zero regression
- **WHEN** Blueprint-editable fields previously typed as `uint32` (such as `CooperationGroupId`, `RngSeed`, `NavFlags`) are adapted to `int32` for UE reflection
- **THEN** the core kernel SHALL preserve exact deterministic behavior and all 6 Phase 1 3600-frame benchmark scenarios SHALL continue to pass without regression

### Requirement: Tuning Data Asset
The plugin SHALL provide `UTcnNavTuningDataAsset` deriving from `UPrimaryDataAsset` to author and share `FTcnNavTuningParams` presets in the UE Editor.

#### Scenario: Authoring and applying tuning asset
- **WHEN** a designer configures `MinWait`, `MaxWait`, `BackPenalty`, or other tuning thresholds on a `UTcnNavTuningDataAsset` and supplies it during world initialization or runtime override
- **THEN** the subsystem SHALL apply those parameters to the target navigation world without altering core defaults for other worlds

### Requirement: SoloAS UE 5.9 Reflection Safety Contract
All public `UFUNCTION` APIs across `TireflyCombatNavigation` SHALL comply with the 6 SoloAS UE 5.9 reflection rules, including returning lightweight structs by value or via `bool` plus `Out` parameters and NEVER returning `const FStruct&` or container references.

#### Scenario: Public API reflection audit
- **WHEN** all public headers under `TireflyCombatNavigation/Public/` are inspected for `UFUNCTION` declarations
- **THEN** zero `UFUNCTION` declarations SHALL return `const FStruct&` or `TArray<...>&`, zero templates or `TFunction` parameters SHALL be exposed in reflected signatures, and zero host gameplay terms (team/faction/HP/mana/skill/aggro) SHALL appear
