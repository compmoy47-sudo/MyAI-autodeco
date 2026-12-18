# MyAI Auto Deco

An AI-assisted Geometry Dash level decoration mod for Geode.

## Current implementation

- Scans the active editor level and classifies solid blocks, hazards/slopes, and occupied decoration regions.
- Detects exposed top and bottom surfaces, subtracting portions hidden by overlapping solids.
- Produces deterministic decoration candidates with clearance checks and bounded output.
- Draws an in-editor preview with distinct marker colors.
- Provides density controls in the editor.
- Can create decorative rods, brick accents, and glow objects from the candidate plan.
- Tracks objects generated during the current editor session so Clear removes only those tracked objects.
- Uses the editor's object creation/removal APIs with undo enabled.

## Editor controls

- **Preview** — rescan the current level and show the proposed placement.
- **Generate** — rescan, then create up to 2,500 decorative objects.
- **- / +** — lower or raise decoration density.
- **Clear** — remove tracked generated objects and clear the preview.

Generated objects are ordinary Geometry Dash objects and can be edited after creation. Tracking currently lasts for the active editor session; persistent generated-object tagging across closing and reopening a level is a future milestone.

## Safety and design principles

- Original level objects are never intentionally removed or overwritten.
- Generation is capped to avoid creating an excessive number of objects in one operation.
- Hazard and occupied regions are treated as placement blockers.
- The same level geometry and settings produce deterministic candidate positions.
- Clear only targets generated object IDs tracked by the current mod instance.

## Build

Push to `main` or run **Build Geode Mod** in the Actions tab. Download the Windows `.geode` artifact from the completed workflow.
