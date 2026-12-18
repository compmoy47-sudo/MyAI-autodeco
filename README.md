# MyAI Auto Deco

A style-driven Geometry Dash level decoration mod for Geode.

## Current generator

The generator has moved away from uniform random-looking point placement toward deterministic, block-aware compositions:

- Retains solid block rectangles as geometry, not only their exposed edges.
- Adds a focal inset panel and paired corner details to sufficiently large blocks.
- Uses wider-spaced silhouette trim to connect the details into a consistent visual rhythm.
- Adds sparse ambient glow only in Neon and Hell styles.
- Changes composition rules between Neon, Industrial, Hell, and Nature.
- Preview now draws simple shape glyphs (panels, edge strips, corner crosses, supports, and glow dots) rather than identical dots.
- Generation is bounded and checks hazards and existing decoration before placing candidates.

## Editor controls

- **Preview** — rescan the current level and show the proposed composition.
- **Generate** — rescan, then create the planned objects.
- **- / +** — lower or raise decoration density.
- **Style** — cycle Neon → Industrial → Hell → Nature.
- **Clear** — remove tracked generated objects and clear the preview.

## Important limitations

This is an early procedural composition system, not yet equivalent to the visual quality or feature depth of Jade AI Auto Decorator. The current styles change placement patterns, but do not yet provide a complete custom sprite atlas, sophisticated color grading, background scenery, hazard-specific art, or music-synced effects. Generated objects use existing Geometry Dash object IDs, so visual quality depends on the selected object assets and the level's base palette.

Generated-object tracking currently lasts for the active editor session; persistent tagging across closing and reopening a level remains future work. Runtime appearance and object-ID behavior still need in-game testing.

## Build

Push to main or run Build Geode Mod in the Actions tab. Download the Windows GEODE artifact from the completed workflow.
