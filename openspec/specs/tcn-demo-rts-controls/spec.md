# tcn-demo-rts-controls Specification

## Purpose
Provide WC3-style top-down camera navigation, RTS marquee selection and command inputs, and the dedicated /TireflyCombatNavigation/Map/L_TcnDemo playable level in TireflyCombatNavigationDemo.

## Requirements

### Requirement: WC3 Top-Down Camera and Dedicated L_TcnDemo Level
The Demo module SHALL provide `ATcnDemoGameMode`, `ATcnDemoPlayerController`, `ATcnDemoCameraPawn`, `ATcnDemoHud`, and a dedicated plugin map `/TireflyCombatNavigation/Map/L_TcnDemo` (leaving `L_AutoTestDev` untouched), featuring a WC3-style ~56° pitch camera with clamped panning (WASD / Arrow keys / Middle-mouse drag), wheel zoom (680–2650 with dynamic 48°–62° pitch), and Space camera reset.

#### Scenario: Opening L_TcnDemo and starting PIE
- **WHEN** the user opens `/TireflyCombatNavigation/Map/L_TcnDemo` and clicks Play In Editor
- **THEN** the viewport shows the full 2560×2048 arena from the default 56° overhead angle with the `dense32v32` preset ready in `Setup` mode and mouse cursor visible for RTS interaction.

### Requirement: WC3 RTS Selection and Command Input Parity
`ATcnDemoPlayerController` and `ATcnDemoHud` SHALL support left-click single selection, left-drag green marquee box selection, Shift multi-selection, double-click same-team same-archetype selection, right-click ground reposition (in `Setup`) or move/focus-fire (in `Running`/`Paused`), `A` + left-click Attack-Move, `S` Stop, `H` Hold Position, and `ESC` cancel Attack-Move.

#### Scenario: Box selection and Attack-Move order
- **WHEN** the user drags a left-mouse marquee box over multiple units and presses `A` followed by left-clicking ground
- **THEN** all units inside the green selection box are selected and issued an Attack-Move group order toward the clicked ground coordinate.

#### Scenario: Setup mode right-click repositions formation
- **WHEN** the user selects units in `Setup` mode and right-clicks a new ground position
- **THEN** the selected units immediately translate while preserving relative formation offsets, update their TCN footprints, and save the updated layout snapshot.
