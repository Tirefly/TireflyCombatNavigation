# tcn-demo-hud Specification

## Purpose
Provide a pure C++ procedural Slate HUD and scrollable control sidebar in TireflyCombatNavigationDemo for live metrics, simulation controls, preset loading, unit editing, 6-parameter hot-tuning, and per-team archetype stat editing with zero .uasset dependencies.

## Requirements

### Requirement: Pure C++ Procedural Slate HUD Without UAsset Dependencies
The Demo HUD (`STcnDemoHudWidget`) SHALL be constructed entirely in C++ Slate with zero `.uasset` / Blueprint widget dependencies, presenting top status/metrics bar, bottom selection inspector, victory banner, and right-hand scrollable control sidebar.

#### Scenario: Top HUD and selection inspector update live during simulation
- **WHEN** the simulation runs and the user selects 0, 1, or multiple units
- **THEN** the top bar displays current mode, blue vs red alive counts, simulation time/frame, and skill/review/diagnostic counters, while the bottom bar shows detailed single-unit stats (team, archetype, HP/MP, skill casts, attack/speed/range, review state) or multi-unit selection summary.

### Requirement: Simulation Controls, Preset Management, and Live Unit Editing
The sidebar SHALL provide Start/Pause/Resume/Reset/Single-Step controls, continuous 0.25x–4x speed slider with quick-select chips (0.25x, 0.5x, 1x, 2x, 4x), 6-preset selector with description and Load button, and Add/Delete unit controls by team and archetype.

#### Scenario: Speed scaling and single-step execution
- **WHEN** the user changes speed to 2x or pauses and clicks Single Step
- **THEN** the arena steps 30Hz logic frames at 2x rate while running, or advances exactly one deterministic 1/30s frame when single-stepped in `Paused` mode.

### Requirement: Live Tuning Sliders and Team Archetype Stat Configuration
The sidebar SHALL expose all 6 runtime navigation tuning sliders (`MinWait`, `MaxWait`, `BypassLockFrames`, `BackPenalty`, `RevisitPenalty`, `PathSwitchMargin`) with Restore Default and Degrade to Pure WC3 (`MinWait=0`) buttons, plus per-team (Blue/Red) Tank/Melee/Ranged editors for HP, Damage, AttackSpeed, MoveSpeed, and AttackRange.

#### Scenario: Hot-tuning MinWait and MaxWait preserves active review timers
- **WHEN** the user drags the `MinWait` or `MaxWait` slider during active combat
- **THEN** `MaxWait` automatically stays >= `MinWait`, the updated `FTcnNavTuningParams` is pushed to `UTcnNavSubsystem::ApplyTuningOverride` immediately, and active retreat-review timers are not reset.

#### Scenario: Editing team archetype stat updates matching units immediately
- **WHEN** the user changes Blue Ranged MoveSpeed or AttackRange in the sidebar
- **THEN** all matching alive Blue Ranged units update their combat stats and synchronize `UTcnNavSubsystem::UpdateUnitDynamicStats` immediately.
