# Vulkan Vegetation Studio (`vulkan_vegetation_studio.exe`)

Standalone procedural vegetation authoring, 3D foliage painting, LOD optimization, and engine asset publishing suite running on the engine's Vulkan 1.3 renderer.

## Overview

`vulkan_vegetation_studio.exe` shares the same cooked formats (`*.vcrasset.json`, `*.vcrmesh`, `*.vcrmaterial.json`, `*.vcrtexture.json`, PNG textures) and shaders as `vulkan_cube` and `vulkan_editor`, allowing both human artists and autonomous AI agents to create, tune, stress-test, and publish vegetation straight into engine game projects.

The tree fern, lace cyathea and windward palm styles cook separate, twisted leaflet strips on both sides of each rachis for LOD0 and LOD1. Their coarser crowns reuse the same atlas and sample attachment points from the full crown. This keeps the dry skirt and upright young leaves distributed throughout the six levels.

## Archetypes & Built-in Presets (21 Presets Across 6 Archetypes)

| Archetype (`VegetationArchetype`) | Built-in Presets | Notes |
| --- | --- | --- |
| `grass_patch_gpu` | `meadow_fescue_gpu`, `steppe_dry_grass_gpu` | GPU-animated blade patches validated with `validate_gpu_grass_submesh` across LOD0–LOD5 |
| `grass_tuft` | `wild_fern_tuft`, `wetland_reed_clump`, `meadow_rush_tile`, `rainforest_alocasia`, `inlet_sword_fern`, `inlet_maidenhair`, `inlet_asplenium` | Ground tufts, a tileable rush bed, wetland reeds and arching elephant-ear leaves on individual petioles |
| `bush` | `forest_hazel_bush`, `arid_scrub_bush` | Multi-stem branching woody shrubs |
| `broadleaf_tree` | `silver_birch`, `ancient_oak`, `autumn_maple`, `winter_bare_oak`, `rainforest_fig` | Recursive branching crowns, full/sparse/bare foliage states, fig buttresses and hanging roots |
| `conifer_tree` | `nordic_pine`, `alpine_spruce` | Whorl-tiered coniferous silhouettes |
| `palm_tree` | `tropical_coconut_palm`, `desert_date_palm`, `rainforest_tree_fern` | Curved trunks, palm or pinnate fern fronds, optional dry skirt |

The rainforest presets can be regenerated through the same CLI, MCP and editor entry points. In a broadleaf recipe, `growth.buttress_reach_meters` controls the radial extent of the trunk buttresses. Positive values also enable hanging roots below primary limbs on the three nearest LODs. The `tree_fern` and `alocasia` foliage styles use separate transparent botanical sources.

The **Fork asymmetry** control in the Growth panel sets `growth.fork_asymmetry` (0–1) for broadleaf trees. With a positive value, the trunk grows scaffold limbs with unequal forks and attached leaf sprays. Coarser LODs retain a subset of the same branch sockets. Zero preserves the original recipe generator.

`sword_fern` produces narrow arching fronds on a creeping rhizome, `maidenhair` carries fan-shaped pinnae on long dark stipes, and `nest_fern` grows a rosette of strap-shaped leaves. The terrestrial and epiphytic forms share the grass-tuft archetype. Set `growth.frond_count` and `growth.frond_arch` to control the rosette. All three styles retain an angularly distributed subset of the original fronds through six exported LODs. `fig_spray`, `lace_cyathea` and `windward_palm` provide additional cutouts for broadleaf and palm recipes.

## Continuous grass cover

In **Grass coverage**, enable **Seamless grass tile** for a GPU patch or a mesh tuft. The two GPU grass presets and **Meadow Rush (Mesh Tile)** open with it enabled. Previously saved recipes open with their original layout. **Preview 10 x 10 tiles** shows how neighboring tiles meet.

- **Center density** and **Edge density** set the fraction of candidate roots kept at the center and perimeter. Use 1 and 1 for a uniform meadow. Try 1 and 0.25 for dense centers, or swap them for dense edges.
- **Transition softness** widens the gradient between the two densities. Zero gives a sharp change halfway from center to edge. One spreads the transition across that entire distance.
- **Tile overlap** sets the shared fraction of the tile width, up to 0.45. Adjacent tiles gradually hand off density in that strip and at four-way corners. The displayed **Tile pitch** gives the resulting center-to-center spacing.
- **Tufts per tile** sets the mesh plant budget. Each tuft keeps its attached stems and leaves. GPU tiles use **Blade / Clump Count** as their blade budget. Both budgets apply before density and overlap.

Export the tile, select its main model in the level editor, and choose **Vegetation scatter → Placement → Tiled surface**. Set the area and click **Create vegetation layer**. The editor reads the pitch from the model and fits whole rows and columns to the rectangle. The layer inspector supports pitch, density-mask painting and import. Heightfield layers follow the local terrain triangle. The same layer loads in Play and in the standalone game. Via MCP, use `editor.landscape.scatter_model` with `procedural: true` and the exported `tile_pitch` in metres.

The **Grass Tile Meadow** project in the shared projects directory opens a 32 × 20 m hillside with three GPU density profiles and a mesh rush bed. In Play, press **1** for the view from the meadow, **2** for the overview, or **3** to look down on waves crossing the blades. Use **WASD** and the mouse to move around.

### Wind waves

Enable **Wind waves** on a GPU grass or mesh tuft recipe. **Direction** sets the direction of travel in the world's XZ plane (0° points along +X). **Wavelength** sets the distance in metres between crests, and **Wave speed** controls how quickly they cross the ground. At zero speed, the wave holds its position. **Blade bend** controls the lean. **Wind sheen** controls how strongly the blades catch the light as a crest passes. Roots stay anchored. Neighbouring assets with the same direction, wavelength and speed share one wave, including across rotated tiles and LOD changes.

Use **Preview 10 x 10 tiles** to see the wave travel. **Cook & Export** saves the controls in the recipe and writes them into the cooked grass materials. The level editor and standalone game use those materials directly. Existing recipes can enable the effect in the same panel. With voxel GI, moving blades receive indirect light and cast animated raster shadows. Static terrain and plants still supply the voxel occlusion.

## Key Studio Workflows

- **Seasonal / Foliage Variations**: Switch instantly between `full`, `sparse`, and `bare` crown states (`bare` strips foliage submeshes while keeping bark skeleton intact).
- **Interactive 3D Crown Painting & Pruning**: In `Hero x1`, enable the brush to edit at LOD0. Click a leaf to center a spherical tint, autumn, dry, or pruning stroke on its surface. Cutouts in the leaf atlas let the brush reach foliage behind them. A click on bark or in an empty gap leaves the recipe intact. On GPU grass, the brush follows the animated blade and saves the center in its resting pose, so reopening the recipe reproduces the same edit. Brush radius and falloff control which nearby clusters or blades are affected.
- **Photorealistic & Procedural PBR Atlases**: Composites the botanical cutout & seamless bark library in `projects/vegetation_studio/assets/vegetation/` (`foliage_{birch,oak,shrub,conifer,palm}.png`, `bark_{birch,oak,pine,shrub,palm}.png`, with procedural fallback if absent) into `1024×1024` (`256/512/1024/2048` configurable) 4×4 botanical sprig & 1×8 horizontal palm frond PBR sets (`foliage_atlas` sRGB + alpha dilation, `foliage_normal`, `foliage_orm` with packed AO in `R`, gloss-calibrated roughness in `G`), `512×512` (`128..1024`) seamless bark PBR sets (`bark_albedo`, `bark_normal`, `bark_orm`), and `256×256` GPU grass blade PBR sets (`grass_albedo`, `grass_normal`, `grass_orm`), previewed live inside Vulkan UI thumbnails (`RenderPreview`). Supports explicit `bark_style` / `foliage_style` texture overrides and independent `foliage_gloss` (`0..1` controlling dielectric `ior` and leaf/grass roughness) alongside coverage-preserving alpha-cutout mipmaps and volume-conserving `LOD0`–`LOD5` canopy decimation.
- **Bark Roughness** sets the base value baked into the green ORM channel. Furrows and photographic grain add local variation. Regenerate an existing recipe to update its maps and material together.
- **5 Scalability Arenas**:
  - `hero_single` (1 hero plant, interactive 3D crown painting)
  - `lod_lineup` (LOD0–LOD5 displayed simultaneously side by side regardless of camera distance)
  - `grove_100` (100 trees or patches with distance-based LOD selection and frustum/occlusion culling)
  - `forest_2500` (2,500 instances stress arena)
  - `meadow_10000` (10,000 instances high-density stress arena)
- **Optimization Budget Lab**: Tracks LOD0–LOD5 vertices/triangles/submeshes/geometric error, packed vs float vertex memory savings, RGBA texture budget, alpha overdraw estimate, budget grade (`A`–`D`), real-time FPS / 1% low / CPU & GPU ms timings, and resident GPU memory.

## Cooked Package Output Format

Exporting `<slug>` to `<project_dir>/assets/<category_subdir>/<slug>/` (or via `--out-asset-root <dir>`) produces:

- `<slug>.vcrveg.json` — lossless procedural recipe + paint strokes sidecar (`schema: vcr.vegetation_recipe`)
- `<slug>.vcrasset.json`, `<slug>_lod1.vcrasset.json`, `<slug>_lod2.vcrasset.json`, `<slug>_lod3.vcrasset.json`, `<slug>_lod4.vcrasset.json`, `<slug>_lod5.vcrasset.json`
- `<slug>.vcrmesh`, `<slug>_lod1.vcrmesh`, `<slug>_lod2.vcrmesh`, `<slug>_lod3.vcrmesh`, `<slug>_lod4.vcrmesh`, `<slug>_lod5.vcrmesh`
- `materials/bark.vcrmaterial.json`, `materials/foliage.vcrmaterial.json` (and/or `materials/grass_blade.vcrmaterial.json`) with `occlusion_in_metallic_roughness: true`
- `textures/*.vcrtexture.json` + `.png` PBR texture sets (`bark_albedo/normal/orm`, `foliage_atlas/normal/orm`, `grass_albedo/normal/orm`)

Both `vulkan_vegetation_studio` and `vulkan_editor` open `.vcrasset.json` / `.vcrveg.json` natively via `load_cooked_model_asset`, `load_cooked_texture_asset`, `open_vegetation_package`, and `list_project_vegetation_assets`.

Export stages the recipe, materials, textures and all six LODs beside the asset root. It loads each model and texture through the engine before updating the project. Existing scene references keep their paths. A failed replacement restores the previous outputs and preserves other files in the package folder. If a studio process exits during publication, the next export to the same package recovers the interrupted update. Other instances can export different packages at the same time. If rebuilding the preview fails, the viewport keeps its last model. `veg.get_state` exposes `preview.pending` and `preview.error`. Export uses the current recipe even when the viewport still shows the previous one.

## CLI & Agent Usage

```powershell
# Launch interactive studio with validation
scripts\run_vegetation_studio_windows.cmd

# Headless generation + cook straight into a project or explicit asset root
build\windows-release\bin\vulkan_vegetation_studio.exe --cli-generate --preset tropical_coconut_palm --project C:\path\to\project
build\windows-release\bin\vulkan_vegetation_studio.exe --cli-generate --preset forest_hazel_bush --out-asset-root C:\path\to\assets

# GUI + Vulkan validation smoke run
build\windows-debug\bin\vulkan_vegetation_studio.exe --smoke-frames 20 --validation

# Dedicated MCP stdio server (JSON-RPC 2.0, protocolVersion 2025-11-25)
build\windows-debug\bin\vulkan_vegetation_studio.exe --mcp-stdio --validation
```

The crown brush groups one drag into one undo step. Use `Ctrl+Z` to undo and
`Ctrl+Y` or `Ctrl+Shift+Z` to redo. Clear Paint can be undone. The studio keeps
32 recent gestures. Samples from a reopened recipe can be undone individually.
At the 256-sample limit the current painting stays intact.

Gold dots mark recent crown picks while the studio generates the six LODs and textures in the background. The viewport updates during long drags and finishes the last edits on release. Export uses the current recipe, including dabs whose preview is still baking. `veg.get_state` reports the bake status in `preview.pending` and `preview.error`.

## MCP Tools (17 tools)

1. `veg.list_presets` — List all 21 built-in presets across the 6 archetypes.
2. `veg.get_state` — Return active `recipe`, `bounds`, `report`, `arena`, `camera`, `lighting`, `paint_brush`, and `metrics`.
3. `veg.apply_preset` — Switch active preset by `preset_id` with optional `seed`.
4. `veg.set_recipe` — Merge partial or full recipe JSON changes and regenerate LODs.
5. `veg.randomize_seed` — Assign a new deterministic seed and rebuild.
6. `veg.paint_foliage` — Apply a 3D spherical stroke (`tint`, `autumn`, `dry`, `prune_bare`).
7. `veg.clear_paint` — Remove all paint/pruning strokes.
8. `veg.set_arena` — Switch between `hero_single`, `lod_lineup`, `grove_100`, `forest_2500`, `meadow_10000`.
9. `veg.set_camera` — Position/target camera, set vertical FOV, or auto-frame arena bounds.
10. `veg.export_to_project` — Export cooked engine assets + `.vcrveg.json` sidecar to a project.
11. `veg.open_from_project` — Load an existing `.vcrveg.json` or `.vcrasset.json` package cleanly.
12. `veg.list_project_vegetation` — Scan a project's assets directory for `.vcrveg.json` packages.
13. `render.get_metrics` — Live FPS, 1% low, CPU/GPU timings, culling statistics, and resident VRAM.
14. `capture.screenshot` — Capture the Vulkan frame as inline PNG `ImageContent` and optional PNG file.
15. `engine.quit` — Cleanly shut down the studio.
16. `veg.undo_paint` — Undo a brush gesture or restore a cleared crown.
17. `veg.redo_paint` — Reapply the last undone brush edit.
