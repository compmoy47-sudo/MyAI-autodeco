# MyAI Auto Deco

An AI-assisted Geometry Dash level decoration mod for Geode.

## Project status

The repository is being developed in milestones. The current implementation includes a deterministic, geometry-driven decoration planner that turns detected surface segments and keep-out regions into reproducible decoration candidates.

The planner is deliberately separated from Geometry Dash bindings. This lets placement rules be tested and improved independently before connecting them to editor objects and save/undo behavior.

## Planned milestones

1. **Build and planner foundation** — Geode Windows build, deterministic placement engine, collision/keep-out filtering.
2. **Editor integration** — read active level geometry and create real editor objects safely.
3. **Creator workflow** — preview, generate, regenerate, clear generated objects, and undo integration.
4. **Visual quality** — coherent palettes, multiple decoration styles, density controls, edge treatment, negative-space awareness.
5. **Advanced generation** — section-aware composition, gameplay-mode awareness, and optional music-aware accents.

## Design principles

- Never overwrite the creator's original objects.
- Generated objects must be identifiable so they can be previewed, removed, or regenerated without touching existing decoration.
- The same level and settings should produce the same result unless the seed is changed.
- Placement must respect hazard/gameplay keep-out regions.
- Expensive analysis should be separated from editor rendering and performed in bounded batches.

## Build

Push to `main` or run **Build Geode Mod** in the Actions tab. Download the Windows `.geode` artifact from the completed workflow.
