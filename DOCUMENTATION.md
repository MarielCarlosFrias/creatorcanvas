# CreatorCanvas — Technical Documentation

Technical reference for CreatorCanvas: architecture, data model, rendering, persistence, i18n, testing, build/packaging, conventions, and known limitations.

**Scope of this document:** current **`main`**, version **0.3.0**. Last tagged release is **v0.3.0** (2026-11-26). This branch includes the complete M0–M23 foundation and, after it, the AI/adjustments/layer-comps/web-slices work plus: multi-layer clipboard with cross-document asset remapping, persistent document/layer-space selections, Canvas Size/Rotate with undoable selection/guide/slice transforms, Image Size/Resample, Transform Selection, editable Smart Filters, hybrid SVG/PDF export, minimal PSD composite import and PSD/PDF/SVG Batch processing, draggable rulers/guides, Navigator and Swatches panels, and substantial correctness/performance work in grouping and the rendering caches. The CMake `project()` version is **0.3.0**.

## Table of contents

1. [Overview](#1-overview)
2. [Milestone history](#2-milestone-history)
3. [Architecture](#3-architecture)
4. [Data model & Layers](#4-data-model--layers)
5. [Rendering & raster processing](#5-rendering--raster-processing)
6. [Canvas & interaction](#6-canvas--interaction)
7. [AI Background Removal](#7-ai-background-removal)
8. [Internationalization](#8-internationalization)
9. [Persistence — the `.creatorcanvas` format](#9-persistence--the-creatorcanvas-format)
10. [Export](#10-export)
11. [Commands and undo/redo](#11-commands-and-undoredo)
12. [Testing & Verification](#12-testing--verification)
13. [Build & distribution](#13-build--distribution)
14. [Roadmap](#14-roadmap)
15. [Conventions](#15-conventions)
16. [Known limitations](#16-known-limitations)

---

## 1. Overview

CreatorCanvas is a layer-based image editor aimed at digital content creators. Typical flow: *pick a platform preset or layout template → compose images, shapes, and brush strokes → style text (outline, shadow, gradient) → crop / cut out / adjust color / remove background → export PNG, JPEG, WebP, hybrid SVG or PDF*. PSD flattened composites can also be imported (8/16-bit source grayscale/RGB, raw or PackBits RLE; output is converted to 8-bit).

**Shipped in v0.2.1 (M0–M23):** document model, command stack, ZIP+JSON projects, software canvas renderer, transform gestures, layers panel, text + shape tools, settings, export, autosave, start screen, packaging, snapping, paint/fill, text gradients, shear, image inspector, ONNX background removal, multi-select, group/align/distribute, grid, safe zones, templates, crop/scissors/wand/clone/flood-fill/gradient/retouch/healing/marquee tools, the modular `cc_tools` architecture, Photoshop-style layer drag-and-drop, clipping masks, perspective mockups, pen (Bézier) tool, batch processing, workspace layouts, and customizable shortcuts.

**Stack:** C++20, Qt 6 Widgets, ONNX Runtime (C API), CMake presets, QTest, ZIP archives via vendored `miniz`.

## 2. Milestone history

| Milestone | Delivered |
|---|---|
| `m0` / `m1` | Application skeleton — CMake, `LogService`, `SettingsService`, document/layer model + serialization |
| `m4-canvas` | Canvas MVP: pan/zoom, checkerboard, software renderer, status bar |
| `m5-new-document` | New Document dialog — social presets, geometry, background fills |
| `m6a-import` | Image import, `AssetStore`, media embedded in the project archive, undo/redo |
| `m6b-transform` | `AffineTransform`, `contentBounds`, selection handles, gestures, Layer menu |
| `m7-layers-panel` | Layers panel: drag reorder, visibility, lock, context menu, focus-on-double-click |
| `m8-text` | Text tool: add text, inline WYSIWYG, inspector, wrap box |
| `m9-text-effects` | Outline and drop shadow, serialized on the layer |
| `m10-save-open` | Save/Open/Save As, unsaved-changes prompt, settings (language + autosave) |
| `m11-export` | PNG/JPEG/WebP with quality and scale, headless offscreen render |
| `m12-autosave` | Autosave + emergency session recovery |
| `m13-start-screen` | Preset cards, recent projects with thumbnails, custom canvas |
| `m14-packaging` | Linux DEB, AppStream, SVG icon, Windows portable ZIP |
| `m15-snap` | `SnapEngine` + on-canvas guides during drag/resize |
| `m16-paint` | `ImageProcessing` brushes (Brush, Pencil, Highlighter, Airbrush, Eraser) + flood fill |
| `m17-blend` | Layer opacity + **seven** `QPainter` blend modes (see §4) |
| `m18-adjustments` | Image Inspector color/blur/sharpen/presets (baked assets) |
| `m19-text-styling` | Two-stop linear/radial text gradients; shear X/Y on `AffineTransform` |
| `m20-ai-removal` | ONNX `u2netp` (and custom models), cooperative cancellation, `--smoke-test` |
| `m21-composer` | Multi-select, align/distribute/group, grid, safe zones, templates, crop/scissors/wand/clone |
| `m22-tools-dnd` | Modular tool system (`ICanvasTool`, `ToolContext`, `cc_tools` library) & Photoshop-style layer drag-and-drop with undo/redo |
| `m23-photocraft-tools` | Marquee selection (rect/ellipse, Shift add/Alt subtract, feather), Gradient (linear/radial, selection mask), Retouch brush (blur/sharpen/smudge/dodge/burn/sponge), Spot Healing + Red Eye, tool grouping and responsive toolbars |
| `v0.2.1` (tag, 2026-11-04) | Ships M0–M23 plus 147 fix/perf/CI commits: mockup perspective (real 4-corner warp, free-form, click order, live preview, Esc cancel), clipping masks (also inside groups, export-aware), pen (Bézier) tool, batch processing, workspace layouts, shortcut customization, scanline flood fill / magic wand, lazy asset encoding, and packaging/CI repairs (DEB smoke test, NSIS) |
| post-`v0.2.1` (`main`) | Responsive layout refactor (docks auto-hide/restore, compact toolbars), ActionManager shortcut registry with `QSettings` persistence and per-action reset, Swedish (`sv`) translation, clipping-mask fixes (base-layer alpha, refusal feedback) |

## 3. Architecture

### Module diagram

```
┌──────────────────────────────── ui/ ─────────────────────────────────────┐
│  MainWindow · StartScreen · LayersPanel · Text/Shape/Image inspectors    │
│  AIBackgroundDialog · MaskEditCanvas · Dialogs · CanvasView              │
└───────▲───────────────────────────────▲───────────────────▲──────────────┘
        │ user intents (commands)       │ active tool       │ repaint requests
        │                               ▼                   │
        │                       ┌─── tools/ ───┐            │
        │                       │ ICanvasTool  │            │
        │                       │ SelectTool   │            │
        │                       │ MarqueeTool  │            │
        │                       │ CropTool     │            │
        │                       │ ScissorsTool │            │
        │                       │ PenTool      │            │
        │                       │ PaintTool    │            │
        │                       │ RasterTools  │            │
        │                       │ PaintExtras  │            │
        │                       └───────┬──────┘            │
        │                               │ delegate ops      │
┌───────┴──────────── core/ ────────────▼───────────────────┴─────── rendering/ ──┐
│  Document · Layer tree · CommandStack · LayerComps · WebSlice            │
│  ProjectFile (ZIP+JSON+Thumbnail) · AssetStore · ColorSpace              │
│  AffineTransform · SnapEngine · TemplateFactory                          │
│  ImageProcessing (raster ops) · BackgroundRemover (ONNX)                 │
│  renderDocument() — QPainter compositor (no GPU path)                    │
└──────────────────────────────────────────────────────────────────────────┘
   services/     SettingsService · AutosaveService · RecentFiles · LogService · PresetStore
   imageio/      ImageImporter · DocumentExporter   (compiled into cc_core)
   localization/ I18nService + JSON catalogs
```

CMake targets (`src/CMakeLists.txt`):

| Target | Sources |
|---|---|
| `cc_core` | `core/*` + `imageio/*`, links Qt Core/Gui, `miniz`, ONNX Runtime |
| `cc_tools` | `tools/*` (`ICanvasTool`, tools suite), links `cc_core` |
| `cc_rendering` | `rendering/CanvasRenderer.*` + `rendering/IRenderer.*` |
| `cc_services` | settings, autosave, recents, log, presets |
| `cc_localization` | i18n + locale `.qrc` |
| `cc_ui_coordinators` | `ui/exportcoordinator.*` + `ui/batchcoordinator.*` + `ui/mainwindowutil.*`, compiled once for app and window tests |
| `creatorcanvas` | `main.cpp` + `ui/*` (output name `CreatorCanvas`) |

There is **no** `src/platform/` tree and **no** `core/paint/` module — raster drawing lives in `cc::ImageProcessing`. The compositor interface exists since o cache de camadas: `rendering/IRenderer.h` (ver §5).

### Principles

- **Separation of concerns:** `core/` must not include QtWidgets, so unit tests and CI can run with `QT_QPA_PLATFORM=offscreen`.
- **Command pattern:** mutating `Document` / layer structure should go through `core/history/Command`. Undo stores property deltas, not full document clones. `Layer` still has public fields — treat those as a read path, not a second write path (see §16).
- **Async cancellation:** ONNX inference inspects `std::atomic<bool>` cancellation flags so the UI can abort.
- **Archive safety:** zip-bomb limits on entry count and uncompressed size; path traversal rejected; embedded media SHA-256 verified on load.

## 4. Data model & Layers

### Document

`src/core/Document.h` owns the root `GroupLayer`, `AssetStore`, canvas width/height/DPI, the document color space (`ColorSpace`), the pixel selection, Layer Comps (`LayerComp`), Web Slices (`WebSlice`), and a monotonically increasing `revision()`.

### Layer types

All types derive from `cc::Layer` (`src/core/layers/Layer.h`) — **eight** types in total:

- `GroupLayer` — children in paint order (index 0 = bottom).
- `ImageLayer` — `assetId` into `AssetStore` plus `naturalWidth` / `naturalHeight`, an optional non-destructive `alphaMask`, `ImageEffects` (outline, drop shadow, inner shadow, color overlay), an optional `adjustmentLayerId` link (non-destructive adjustments), a per-layer `colorSpace`, and transient render caches (never serialized). Layer base fields include `maskEnabled`, `clipped`, locks, `colorTag`, `notes`, blend/fill opacity, `blendIf`; `maskEnabled=false` disables `alphaMask`/`vectorMask` rendering without deleting it; `notes` is persisted free text.
- `TextLayer` — content, font, box, alignment, `TextEffects` (outline, shadow, gradient).
- `ShapeLayer` — 18 kinds (rectangle, rounded rect, ellipse, line, polygon/arrow/star/badge/speech bubble/heart/triangle/diamond/pentagon/hexagon/cross/checkmark/cloud/explosion); fill or gradient, stroke, corner radius, dashed stroke, star tuning, `ShapeShadow`.
- `BackgroundLayer` — solid fill or gradient.
- `FillLayer` — procedural solid/gradient/pattern fill with dither and layer-alignment options.
- `AdjustmentLayer` — procedural adjustment applied to everything below it (or to the linked image layer when used as a clipping mask): Levels, Curves, Brightness/Contrast, Hue/Saturation, Shadow/Highlight, Vignette, Color Balance, Photo Filter, Channel Mixer, Invert, Threshold, Posterize, Gradient Map (13 types; new ones are always appended to the enum so integers written by older project files keep their meaning — `ProjectFile` bounds-checks against the enum, not a hardcoded count). Parameters are serialized as key/value pairs.
- `VectorLayer` — cubic Bézier path with editable nodes (`VectorNode`), optional fill and/or stroke.

### Shared properties

- `name`, `visible`, `locked` (public fields; `LayerLocks` adds granular transparency/pixels/position/all locks, with group locks inherited by descendants)
- `opacity` — `[0, 1]`, via getter/setter
- `fillOpacity` — `[0, 1]`, affects content only (not effects), like Photoshop
- `blendMode` — see below
- `blendIf` — `BlendIf`: per-channel blend ranges (under/over) applied by the renderer
- `colorTag` — 8 organizing colors
- `clipped` — clipping mask: the layer is masked by the alpha of the accumulated content below it (see §6)
- `linkGroup` — layers sharing a link group move together
- `vectorMask` — optional mask image applied together with `alphaMask`

### Layer masks & styles (actions)
- `layer.invertMask` — invert current layer `alphaMask`; `Document::invertLayerAlphaMask`.
- `layer.applyMask` (menu: Apply Layer Mask) — bake `alphaMask` into pixels (multiplies alpha; clears mask); restores mask + original asset on Undo; `SetLayerImageAssetCommand` + `LayerPropertyCommand<QImage>`; full-size masks only. (Distinct from `SelectionOperations::createMaskFromSelection`, which *creates* a mask from the selection.)
- `layer.removeMask` — clear `alphaMask` (Undo restores it).
- `layer.maskToSelection` — copy `alphaMask` to pixel selection (`SelectionSpace::Layer` when mask matches bitmap, `Document` when matching canvas; otherwise no-op).
- `layer.disableMask` — checkable; toggles `maskEnabled` for `alphaMask`/`vectorMask`; checkmark synced on trigger/undo/redo; `Document::setLayerMaskEnabled`; render caches keyed on `maskEnabled`; persisted.
- `layer.copyStyle` / `layer.pasteStyle` — copy/paste `blendMode`, `opacity`, `fillOpacity`, `blendIf`, and `ImageEffects` (image→image; base styles apply to any layer); single Undo restores prior style; `SetLayerImageEffectsCommand`, `LayerPropertyCommand`, `CompoundCommand`.
- `layer.editNotes` — multiline edit of `notes`; Undoable; persisted; not rendered.
- `transient` — in-memory only (dialog previews); never serialized
- `transform` — `AffineTransform`: translation, rotation (deg), scale X/Y, shear X/Y

### Blend modes (implemented)

`enum class BlendMode` maps to `QPainter::CompositionMode`:

| Enum | QPainter mode |
|---|---|
| `Normal` | `SourceOver` |
| `Multiply` | `Multiply` |
| `Screen` | `Screen` |
| `Overlay` | `Overlay` |
| `Darken` | `Darken` |
| `Lighten` | `Lighten` |
| `Add` | `Plus` |

All **twelve** blend modes defined in the enum are currently mapped to `QPainter` composition modes (the seven above plus ColorDodge, ColorBurn, HardLight, SoftLight, Difference and Exclusion), and all twelve are offered by the Layers panel combo. (Older revisions of this document listed only seven as mapped.)

### Text effects

`TextEffects` (`src/core/layers/TextEffects.h`):

- Outline: enable, color, width
- Shadow: enable, color, offset X/Y, blur (downscale-blur approximation in the renderer)
- Gradient: enable, `type` 0 = linear / 1 = radial, two colors, angle (degrees). **No conical gradient.**

### Templates

`src/core/templates/TemplateFactory` builds starter documents:

| Kind | Size |
|---|---|
| YouTube tech review | 1280×720 |
| YouTube gaming | 1280×720 |
| Instagram promo | 1080×1080 |
| TikTok / Reels | 1080×1920 |

### Layer Comps & Web Slices

Both are modelled in `core/document/` (`LayerComps.h`, `WebSlice.h`), stored on the `Document`, and round-tripped by `ProjectFile` (manifest keys `layerComps` / `webSlices`). They follow the PhotoCraft schema:

- `LayerComp` — named snapshot of per-layer state flags (`applyVisibility`, `applyPosition`, `applyAppearance`) plus `CompLayerState` deltas (visibility, position, opacity, blend mode). `compFromDocument()` captures the current state of the whole tree; `Layer ▸ Layer Comps` opens the panel (save / apply / delete).
- `WebSlice` — named rectangle (`SliceKind::Image` / `NoImage`) with a target `exportFormat` (`png`, `jpg`, `webp`). `File ▸ Web Slices` opens the panel; `exportSliceToImage()` renders each slice.

All mutations go through `LayerCompCommands.h` (`executeAddLayerComp`, `executeApplyLayerComp`, `executeRemoveLayerComp`, `executeAddWebSlice`, `executeRemoveWebSlice`). Applying a comp is **one** undo step: `ApplyLayerCompCommand` snapshots the pre-state of every touched layer. Slices are created from the active selection (its bbox is mapped through the layer transform into document space) or by numeric X/Y/W/H.

## 5. Rendering & raster processing

### Software compositor

`cc::renderDocument()` in `src/rendering/CanvasRenderer.cpp`:

1. Walks the layer tree bottom-up (`composeLayers()` is recursive: a group that needs compositing is rendered into its own buffer, so masks apply between siblings of that group).
2. Multiplies group opacity down the tree; applies `fillOpacity` to content only.
3. Sets `QPainter` transform from `AffineTransform::matrix(contentBounds)`.
4. Sets composition mode from `BlendMode` and applies `BlendIf` ranges.
5. Applies clipping masks: a clipped layer is composed in isolation and masked with the alpha of the accumulated content below (`CompositionMode_DestinationIn`).
6. Draws background fill, procedural fills, shapes, text (with effects), Bézier paths, or the image asset — with alpha/vector masks, and converting the layer's `colorSpace` to the document space when `isColorConversionSupported()` allows.
7. `AdjustmentLayer` parameters are applied to the accumulated result (or to the linked image layer) at render time.

Export and the viewport share this function; `CanvasView` then draws editor overlays (handles, guides, grid, safe zones, tool cursors) on top.

The compositor still recomposes on every paint of a *changed* document, but unchanged layers no longer pay rasterization again:

- `IRenderer` (`rendering/IRenderer.h`) is the compositor seam: `renderDocument(doc, painter, transform, options)` + `clearCaches()`, with `name()` for diagnostics. `SoftwareRenderer` is the historical QPainter implementation; `CachingRenderer` adds a per-layer pixmap cache and is the process default — the free `renderDocument()` delegates to it, so canvas, exporters and the smoke test all benefit with zero call-site changes.
- The **compositing path** (documents with clipping masks or visible adjustment layers) is cached too: one buffer per (document identity, revision, fingerprint, size, scale, interactive mode) — buffers above 96 MB are not cached, so a huge document cannot evict the layer cache. Measured 4.3× on a 5-image + clipped-text document.
- Both cache keys include a cheap **document fingerprint** (type/visible/opacity/blend/locks/tag/clip/masks/assetId per layer — O(layers), far cheaper than recomposing). The revision alone was not enough: the project's convention permits *direct* field mutation (no revision bump), which used to serve stale pixmaps.
- The cache only applies to the **fast path** (no clipping masks, no visible adjustment layers) and only to layers whose rasterization is expensive: **Text, Shape, Vector and Fill**. Image layers have their own mask caches and are excluded; groups, adjustments, clipped layers, layers with alpha/vector masks, `BlendIf`, or the live tool preview are also excluded rather than risk a stale pixmap.
- Cache key: (layer id, `Document::revision()`, device canvas size, `interactive` mode, matrix scale). The revision is monotonic, so any document edit invalidates every old entry — stale pixmaps are impossible by construction. Budget: 512 entries / 256 MB with LRU eviction; `invalidateLayerCache(id)` / `invalidateAllLayerCaches()` / `clearRendererCaches()` drop entries explicitly.
- Each entry covers only the layer's **visible device area** (a small text layer produces a small pixmap), and the blit resets the painter transform — the pixmap is in device coordinates, so it must not be re-scaled by the document transform. Image layers WITHOUT masks/effects/`BlendIf`/clip/preview are cached too; masked ones keep their own mask caches.
- The canvas ambient shadow (16 fill-rects over the whole canvas per paint) and the pixel-selection marching-ants overlay (a CPU loop over the whole mask per paint) are both cached by the view and rebuilt only when their inputs change.
- `ImageLayer` additionally keeps two **transient** caches (full-res and interactive ≤2048 px preview) for masked bitmaps, keyed by asset/mask revisions.

### Raster engine

`cc::ImageProcessing` (`src/core/image/ImageProcessing.{h,cpp}`), not a `core/paint/` package:

| API | Role |
|---|---|
| `paintStroke` | Brush / Pencil / Highlighter / Airbrush / Eraser between two points |
| `floodFill` | Contiguous fill with tolerance |
| `cropImage` / `calculateAspectCropRect` | Crop |
| `scissorsCut` | Keep or punch a polygon; optional crop to bounds |
| `removeBackground` | Magic-wand style color tolerance (not ONNX) |
| `cloneStamp` | Circular clone with hardness/opacity |
| `paintGradient` | Linear/radial gradient between two colors, optional alpha and selection mask |
| `makeShapeSelection` / `combineSelections` | Rectangle/ellipse pixel selections (Alpha8), feather blur, add/subtract union |
| `retouchStroke` | Local brush retouch: Blur, Sharpen, Smudge, Dodge, Burn, Sponge |
| `spotHeal` / `redEyeRemove` | Auto-source healing brush with color transfer; red-pupil neutralization |
| `adjustColors` | Brightness, contrast, saturation, temperature |
| `applyBlur` / `applySharpen` | Spatial filters |
| `applyPresetFilter` | 11 presets: Grayscale, Sepia, Vintage, High Contrast, Vivid Pop, Cyberpunk, Golden Hour, Dramatic Noir, Invert, Posterize, Threshold (`ImagePresets`) |

Paint strokes are sampled from pointer movement (line segments between previous and current point). There is no Catmull-Rom stroke spline.

Image Inspector live preview writes a temporary asset via `Document::setImageLayerAsset`; committing (or cancelling) swaps back to the original or a final baked asset through history.

## 6. Canvas & interaction

`src/ui/canvasview.cpp` is the viewport (`CanvasView`).

- **Pan & zoom:** Space+drag or middle-click; wheel / `+` `-` `1` / `F` fit. Zoom range is implemented in the view (about 10%–3200%).
- **Select:** click, Shift-add, rubber-band; transform handles (scale, rotate, move) for the primary or multi-selection.
- **Select Subject (AI):** `Select ▸ Select Subject (AI)` (`Ctrl+Alt+S`) turns the ONNX silhouette into a pixel selection instead of a cutout — the layer keeps its background and the subject can be copied to a new layer, feathered, inverted or composited. See §7.
- **Snap:** `SnapEngine` against canvas edges/centers and sibling bounds; optional snap-to-grid.
- **Overlays:** selection, multi-selection bounds, snap guides, grid, safe zones (`0` none, `1` YouTube, `2` Instagram, `3` TikTok), **web-slice rects with name/format labels** (drawn whenever the document has slices — the panel is the model, the canvas is the feedback), crop/scissors/clone previews, brush cursor.
- **Text on path** (advanced mode, text inspector): links the text layer to a vector layer so the glyphs follow the Bézier path, with a start-offset slider (0..1). Text longer than the path keeps drawing at the path end instead of vanishing. Text effects are not applied in this mode (documented); an invalid link (path deleted / wrong type) falls back to straight text. `pathLayerId` + `pathOffsetPct` are serialized and validated on load.
- **Text-style presets** (advanced mode, text inspector): `TextStyleStore` ships four built-ins (`Título YouTube`, `Selo / Badge`, `Legenda limpa`, `Gradiente neon`) and persists user styles as JSON (`text_styles.json`). Applying a style pushes font/size/colour/spacing/effects through their own `Command`s (granular undo); saving captures the current text layer.
- **DnD:** dropped image files import as layers.
- **Clipping mask (Photoshop-style):**
  - `Layer::clipped` marks a layer as clipped to the layer below it. The
    renderer composes the layer in isolation and masks it with the alpha of
    the accumulated content below (`CompositionMode_DestinationIn`).
  - **Works inside groups** too: `composeLayers()` (`CanvasRenderer.cpp`)
    is recursive — a group whose subtree needs compositing is rendered into
    its own buffer so masks apply between siblings of that group.
  - **UI:** the layers panel has a clip toggle button; `Layer ▸ Create
    Clipping Mask` (`Ctrl+Alt+G`) and `Layer ▸ Release Clipping Mask`
    (`Ctrl+Shift+Alt+G`) are also available. Clipped rows show a `↳`
    prefix, like Photoshop.
  - **Rules enforced by `Document::setLayerClipped()`:** a clipped layer
    needs a visible, non-clipped layer below it in the same group, and
    adjustment layers cannot be clipped in isolation (they already act on
    the accumulated result).
  - **Export:** exporting a clipped layer (`renderSiblingLayers`) applies
    the same mask, so the exported image matches what is on screen.
- **`CanvasTool` & `ICanvasTool` architecture:**
  - Located in `src/tools/` compiled as static library `cc_tools`.
  - `ICanvasTool` lifecycle: `activate(ctx)`, `deactivate(ctx)`, `drawOverlay(painter, ctx)`, `cursor()`.
  - Input event dispatch: `mousePress`, `mouseMove`, `mouseRelease`, `mouseDoubleClick`, `keyPress`.
  - `ToolContext` encapsulates references to `Document`, `CommandStack`, viewport zoom/pan transforms, selection, and active tool settings.
  - Tools implemented: `SelectTool`, `CropTool`, `PaintTool`, `ScissorsTool`, `PenTool` (cubic Bézier paths), `MagicWandTool`, `CloneStampTool`, `FloodFillTool` (all in `RasterTools.h`), `MarqueeTool` (rect/ellipse), `GradientTool` and `RetouchTool` (6 modes) (both in `PaintExtras.h`), `HealingTool` (spot heal / red eye). The eyedropper is handled by the view, not a tool class.
  - Every raster tool previews through `ToolContext::setLayerPreview` and commits **one** undo step (`ModifyImageLayerCommand`, via `tools/ToolCommit.h`); without a `CommandStack` the edit is applied directly so it can never be lost.
  - Selection convention: the pixel selection (`Document::pixelSelection`) lives in the **active layer bitmap space** (same as wand/scissors), so masking/`createMaskFromSelection` stays consistent; with no image layer selected the marquee uses document space. The AI subject selection (§7) produces its mask in the same space through `SelectionEngine::fromAlphaMask()`.
  - Shortcuts: `V` select, `M` marquee, `X` scissors, `W` wand, `C` crop, `B` brush, `G` gradient, `Shift+G` bucket, `S` clone, `U` retouch, `J` healing, `I` eyedropper, `P` pen (Bézier vector paths — creating a `VectorLayer`), `A` node editing.
  - **Pen gestures:** left-click adds anchor points; **right-click (or Alt+left-click) closes the path** and creates the layer — the view forwards both gestures to the tool instead of opening the canvas menu / the eyedropper while the pen is active. Stroke colour and width live in the tool-options row (same row as the other tools' options); the defaults are visible on the dark theme (accent blue, 3 px).
  - Tool groups are consolidated into **9 Photoshop-style flyout slots** (`ToolSlotButton`, `src/ui/toolslotbutton.{h,cpp}`): one visible tool per slot with a click-hold flyout for the siblings; `Shift`+slot key cycles the visible tool. The same slots and actions are mirrored in the **Tools** menu.
  - Viewport delegates mouse and paint events to `m_activeTool` before legacy fallback handlers. Every `CanvasToolType` in the enum is wired to its own class (`Vector` → `PenTool`, `VectorNodes` → `VectorNodeTool`); a tool without a class of its own is a bug, not a fallback.
  - **Node editing** (advanced mode, `A` or Tools ▸ Edit Nodes) — for the selected `VectorLayer`: drag nodes to move them, drag the orange handles to reshape the curve (mirrored while `smooth`), click on the path to insert a node, double-click a node to delete it (a minimum of 2 is kept), `Alt`+release breaks smoothness. Keys: `Delete`/`Backspace` deletes the selected node (the last one clicked or dragged), `Enter` toggles the path closed/open, `Esc` cancels an in-flight drag. Handles and nodes are hit-tested in the same **local** (content-centred) space; handles of zero length are ignored so they cannot steal a node drag. Each gesture is one undo step via `SetVectorNodesCommand` (`Document::setVectorLayerNodes`).
  - **Numeric transform bar** (`TransformBar`, on the tool-options row): X/Y/W/H/rotation of the selected layer. W/H set scale from the natural size (image layers only; other types keep the fields disabled rather than lying), aspect ratio locked by default, mirror sign preserved. Each edit is one `SetLayerTransformCommand` (mergeable — dragging a spin is a single undo step). The bar refreshes on undo/redo.
- **Photoshop-style Layer Drag & Drop:**
  - `LayerRowWidget` captures mouse drag exceeding `QApplication::startDragDistance()`, generates a semi-transparent drag pixmap of the row, and sets MIME data `application/x-creatorcanvas-layer-id`.
  - `LayerListWidget` provides dynamic drop indicator and computes target index based on cursor position relative to item vertical midpoint.
  - Layer reordering executes through `ReorderLayerCommand` on the `CommandStack`, preserving non-destructive undo/redo history.
- **Adjustments panel** (`Image ▸ Adjustments…`) — 11 entries: Brightness/Contrast, Hue/Saturation, Shadows/Highlights, Vignette, Invert, Posterize, Threshold, Levels (per channel), Curves (per channel, spline shown from the same LUT the engine uses), Channel Mixer, Gradient Map. Live preview (scaled to 480 px), non-destructive by default. In **advanced mode** the panel also shows a live histogram (channels + luminance, with the Levels in/out markers drawn on it).
- **Advanced mode** (`Window ▸ Advanced Mode`, or the checkbox in `Settings ▸ Advanced mode`) — reveals the professional surface: histogram in adjustments, the four advanced adjustment types (Shadows/Highlights, Vignette, Channel Mixer, Gradient Map), the live adjustments section in the image inspector, node editing, text-style presets, the Refine Edge panel, the multi-stop gradient editor (linear/radial/**conical**), and text on path. Off by default and persisted in `SettingsService` (`advanced/mode`). Switching it in the dialog applies immediately (`SettingsService::changed` → `MainWindow::applyAdvancedMode`), without a restart.
- **Command palette** (`Ctrl+K`, also `Help ▸ Command Palette…`) — `CommandPalette` (`src/ui/commandpalette.{h,cpp}`) is a `Qt::Popup` with incremental search over **every** registered action. `ActionManager::allActions()` enumerates the actions (they are children of the manager, in menu order) and `ActionManager::actionId()` maps each one to its stable shortcut-registry id (`file.new`, `layer.duplicate`, …). Every action created in `createActions()` is registered in `registerShortcutActions()`, so extras that used to be orphaned (8 extra shapes, 11 artistic filters, `Select ▸ Modify`, safe zones, layer comps, web slices, advanced mode, sample projects) are searchable and shortcut-configurable. Matching is substring-first with a subsequence fallback ("plp" finds "Paleta…"), disabled actions sink to the bottom, `↑`/`↓`/`PageUp`/`PageDown` move, `Enter` runs, `Esc` closes.
- **One-step PNG copy** (`File ▸ Save PNG Copy…`, `Ctrl+Shift+E`) — `MainWindow::quickExportDocumentPng()` mirrors the layer quick-export: a single file dialog, fixed quality and the result confirmed in the status bar (no modal). The full `ExportDialog` remains for scale/format/quality control.

### How to use the advanced tools (quick guide)

Everything below requires **advanced mode** first (`Window ▸ Advanced Mode`); it persists across sessions.

**Draw a Bézier path → put text on it**
1. Press `P` (or Tools ▸ Create ▸ Pen). Click to add anchor points, **right-click** to close the path — a vector layer is created and selected automatically.
2. Add a text layer (`T`), open the **Text** inspector and expand **Text on Path**.
3. The combo lists the available paths by name (with `(no path)` first). If none exists yet, the panel says so and offers a button that switches to the pen for you.
4. Pick the path; the glyphs follow it. The **offset** slider slides the text along the curve. Text longer than the path keeps drawing at its end instead of vanishing.

**Edit the path's nodes**
1. With the path (vector) layer selected, press `A` (Tools ▸ Create ▸ Edit Nodes). If a non-path layer is selected, the tool picks the most recent path automatically.
2. Drag the squares to move nodes, drag the amber dots to bend the curve, click on the path to insert a node, double-click (or `Delete`) to remove one, `Alt`+release breaks smoothness, `Enter` toggles the path closed/open, `Esc` cancels an in-flight drag. Each gesture is one undo step.

**Non-destructive adjustments**
1. Select an image layer, open **Image ▸ Adjustments…** (or the live section in the Image inspector in advanced mode).
2. Pick a type (Brightness/Contrast, Hue/Saturation, Shadows/Highlights, Vignette, Invert, Posterize, Threshold, Levels, Curves, Channel Mixer, Gradient Map), tune it with the live preview (and histogram for Levels/Curves).
3. **Non-destructive** is checked by default: a linked adjustment layer is created/updated and the original pixels are never baked. Uncheck it to bake into the asset like the old filters did.

**Slices**
1. Draw/open a document, then **File ▸ Web Slices**.
2. Type X/Y/W/H, or make a selection first and click *From selection* (the slice lands where the selection is, mapped through the layer transform).
3. In advanced mode you can drag/resize the pending rectangle directly on the preview. *Export all…* writes one image per slice.

**Layer comps**
1. Compose the document, open **Layer ▸ Layer Comps**.
2. Tick what to capture (visibility / position / appearance), *Save current state*, then change the document freely — applying a comp restores exactly that state, and it's one undo step.
- **Web-slice preview** — the slices panel renders a miniature of the document with each slice rect and label drawn on top (same colour cycling as the canvas), plus the **pending** rectangle described by the X/Y/W/H fields, updated live on every keystroke/spinner change (solid accent outline + `nova [FORMAT]` label), so the final position is judged *before* adding the slice. In **advanced mode** the pending rectangle can be dragged (move) and resized (corner handles) directly on the preview, writing the new document coordinates back into the fields (`SlicePreviewWidget`).
- **Workspace layouts:** `Window ▸ Workspace Layout` (`WorkspaceLayoutDialog`) saves the current dock geometry/state under a user-chosen name and restores or deletes saved layouts; layouts persist in `SettingsService`.
- **Customizable shortcuts:** every registered action is listed in `Help ▸ Keyboard Shortcuts` (`ShortcutDialog`); individual shortcuts can be reassigned, reset to default, or reset in bulk. Defaults are captured at startup and user overrides persist in `QSettings` (`ActionManager::persistShortcut`).
- **Perspective mockup:** `ImageInspector` → Mockup (`MockupDialog`) projects the layer onto a 4-point perspective warp (Photoshop-Distort semantics, click order preserved, free-form mode, live preview, `Esc` cancels). Transient layer, never serialized.
- **Batch processing:** `File ▸ Batch` (`BatchDialog`) applies a set of operations to a list of input files into an output directory, with overwrite protection.
- **Puppet warp:** `PuppetWarpDialog` for mesh-based deformation.

`MainWindow` wires menus, docks, tool option bars, align/distribute/group, start-screen templates, mockups, batch processing, workspace layouts, layer comps (`Layer ▸ Layer Comps`) and web slices (`File ▸ Web Slices`).

### Responsive layout

Breakpoints and tokens live in `src/ui/designtokens.h` (`BreakXS` 620, `BreakSM` 980, `BreakMD` 1440, `UltraCompactWidth` 840, `EditorMinWidth` 800, `HintBreakWidth` 1380).

- **Toolbars:** below `BreakSM`, or when the window height cannot fit the 9 flyout tool slots (`< 760px` and width `< 1300`), the left toolbar is replaced by a horizontal compact toolbar that shares the *same* `QAction`s. The tool options bar always gets its own row.
- **Tool options:** under 1100 px the option labels are hidden and sliders shrink to 64 px, so controls are not clipped; the bar is horizontally scrollable as a last resort.
- **Docks:** at `<= UltraCompactWidth` all inspectors except Layers are auto-hidden, with the user's previous visibility saved and restored when the window grows (Window ▸ Panels still works).
- **Canvas zoom:** `CanvasView` keeps a `m_autoFit` mode. While fit, a resize re-fits the document; after any manual zoom/pan a resize preserves the zoom and keeps the content centered. Changing tools never resets zoom.
- **Dialogs/inspectors:** text/shape inspectors are scrollable; New Document/Export/Settings are resizable within screen-aware maximums.
- **Verification:** `--ui-snapshot <dir>` renders the editor at 1600×1000, 1280×800, 1024×700, 900×620 and 800×520 for each of select/marquee/gradient/retouch/healing, so layout regressions are checkable headlessly.

## 7. AI Background Removal

`src/core/image/BackgroundRemover.{h,cpp}` and `src/ui/aibackgrounddialog.{h,cpp}` (+ `maskeditcanvas` for mask touch-up). Quick removal can also run from `CanvasView`.

- **Engine:** ONNX Runtime C API.
- **Default / preferred models:** `isnet-general-use.onnx`, `u2net.onnx`, `u2netp.onnx`, `isnet-anime.onnx`; `u2netp.onnx` can be fetched by `scripts/fetch_onnx.*`. User may pick another `.onnx` on disk; model validation checks tensor type/count and finite output, not arbitrary ONNX operator compatibility.
- **Resolution order:** installed/bundle `models/` → application/share model dirs → user data `CreatorCanvas/models/` → file picker. `CC_*` model discovery does not grant cloud access; inference is local.
- **Pipeline:** model-specific square input (`m_inputSize`, usually 320; ISNet uses 1024), ImageNet normalize, NCHW inference, resize/feather mask, apply alpha. Inference and model-loading failures are returned to the caller; cancellation is distinct from failure.
- **Cancellation:** `cancelFlag` checked around inference and mask scaling.
- **UI:** dialog controls locked while a run is in flight; quick-AI uses a worker `QThread` and a shared atomic flag.

### Two result modes

The same inference drives two outcomes, selected by the caller (`AiBackgroundDialog`'s `selectionMode` flag):

| Mode | Entry point | Result |
|---|---|---|
| Remove background | `Layer ▸ Remove Background with AI` (canvas context menu, inspector) | The layer receives a non-destructive alpha mask (`LayerPropertyCommand`, one undo step) |
| Select Subject | `Select ▸ Select Subject (AI)` (`Ctrl+Alt+S`) | `Document::pixelSelection` receives the subject as an Alpha8 selection (`SetPixelSelectionCommand`, one undo step) — the layer itself is untouched |

In selection mode the background-color preview control is hidden (irrelevant) and the apply button becomes *Create Selection*. The dialog still exposes the mask touch-up brush (restore/erase), cut level and speck removal, so the silhouette can be refined before it becomes a selection. Conversion from the neural mask to layer space goes through `SelectionEngine::fromAlphaMask()` — smooth-rescale to the layer bitmap plus the usual `SelectionMode` combination semantics.

Setup scripts: `scripts/fetch_onnx.sh` (Linux), `scripts/fetch_onnx.bat` (Windows).

## 8. Internationalization

`src/localization/i18nservice.{h,cpp}`:

- Namespaces: `common`, `editor`, `settings`, `templates` under `resources/locales/<lang>/`.
- Languages: `en` (reference), `pt-BR`, `sv`. `python3 scripts/check_locales.py` verifies JSON validity, exact key parity (currently **1250 reference keys** at the time of writing; run the checker for the current count), `.qrc` coverage and can be complemented with `scripts/check_i18n_hardcoded.py`. Native-language review of any identical-to-English values and direct `QStringLiteral` construction strings still requires human triage; key parity alone does not prove translation quality.
- New language directories under `resources/locales/` are discovered automatically by `I18nService`; every JSON file must also be listed in `resources/locales.qrc` so it is embedded in the application. Run `python3 scripts/check_locales.py` locally (CI also runs it) to verify JSON validity, key parity with `en`, and `.qrc` coverage.
- Translation contributions are welcome. See [Adding or updating a translation](CONTRIBUTING.md#-adicionando-ou-atualizando-uma-tradução).
- Runtime switch in Preferences; UI calls `retranslateUi`.
- Missing key → English catalog → humanized fallback + log warning.

## 9. Persistence — the `.creatorcanvas` format

ZIP archive:

```
project.json                 document state, layers, metadata
thumbnail.png                ~320×180 preview for Recent Projects
media/<uuid>.png             embedded image assets
selection.png                active pixel selection (optional)
selections/<uuid>.png        named saved selections (optional)
```

The manifest carries optional `pixelSelectionSpace` and per-saved-selection `space` metadata (`document` or `layer`), so masks no longer have to match the canvas dimensions. Guides and web slices are also persisted and are transformed together with Canvas Size/Rotate. Save rejects incoherent document-space masks and non-finite guides before creating the file; legacy projects without metadata are inferred by dimensions, with an explicit overload for the ambiguous equal-size case.

`cc::loadProjectThumbnail()` reads only `thumbnail.png` from the ZIP central directory (no full project inflate).

Saves write a temporary file and rename into place (atomic replace on the same volume).

The manifest also carries the document color space, the pixel selection, and the `layerComps` / `webSlices` arrays (data model only — see §4 and §16).

### Zip-bomb / integrity

- Max entries: 2,000
- Max single entry: 128 MB
- Max total uncompressed: 1 GB
- Reject `..`, absolute entry paths, `\`, drive-letter/UNC-style paths, NUL, duplicate entries and unsafe normalization
- Extract only project/media/mask/selection entries; verify actual extracted size as well as central-directory size
- Each media asset must match the SHA-256 stored in the manifest

### TemplateVariables + DataMerge

`services/TemplateVariables.{h,cpp}` renders `{{name}}` / `{{ name }}` with `renderTemplate()`. Names accept ASCII letters, digits, `_`, `.`, `-`, starting with a letter or `_`. `{{` / `}}` in replacement values is inserted literally, never recursively expanded. Optional mode preserves missing placeholders; strict mode reports missing values. Invalid syntax and missing values are reported, not silently rendered; DataMerge additionally rejects placeholders with no matching CSV column. Extra CSV columns without matching placeholders are allowed.

`services/DataMerge.{h,cpp}` exposes `parseCsv()`, `mergeCsv()`, `CsvTable`, `DataMergeResult`. CSV parsing supports quoted fields, escaped `""`, embedded commas/CR/LF, CRLF/CR/LF, UTF-8 BOM, blank physical lines and trailing commas; headers must be non-empty and unique; every data record must match the header width. `mergeCsv(template, csvUtf8, requireAll=true)` returns one rendered string per data record plus per-record errors. Unknown fields are rejected when `requireAll` is true; no files are read/written and no user document mutation occurs.

**DataMergeDialog** (`ui/datamergedialog.*`) exposes template/CSV editing, optional CSV UTF-8 file loading, rendered output, per-record errors, clear; registered `file.dataMerge`. CSV outputs are separated by blank lines; no output file is written automatically.

## 10. Export

`src/imageio/DocumentExporter.{h,cpp}`:

- PNG (lossless), JPEG (flattened onto background), WebP
- Hybrid SVG (`SvgExporter.{h,cpp}`): vector shapes/text/paths where supported, embedded PNG for images/complex compositing; scale changes output dimensions without scaling the `viewBox`
- PDF (`exportDocumentToPdf`): paints through `SoftwareRenderer` directly into `QPdfWriter`, avoiding the caching renderer's pixmap path where possible
- Safe SVG import (`ImageImporter` + QtSvg runtime plugin): safe SVG documents are rendered to an 8-bit PNG asset at intrinsic size (1024×1024 fallback), with output pixel checks. Rejects DTDs, custom/undefined entity declarations or references, processing instructions, scripts/foreign content, event handlers, external/data references and CSS external `url(...)`; only local `#id` references are accepted. Original untrusted SVG is not retained for re-rendering. The Qt SVG image-format plugin is required at runtime (`QtSvg` package in packaged builds); unsupported runtimes report an error.
- PSD import (`PsdImporter.{h,cpp}`): flattened 8/16-bit-source grayscale/RGB composite, raw or PackBits RLE, bounds-checked and re-encoded as 8-bit PNG; 16-bit source samples are converted to 8-bit (high byte retained), not preserved as 16-bit output
- Scale multiplier and JPEG/WebP quality
- `transparentBackground` flag on `exportDocumentToImage()`/`exportLayerToImage()`: keeps the alpha channel (PNG/WebP) or flattens onto white when off — JPEG is always opaque
- `core/color/IccProfiles.{h,cpp}` resolves installed ICC profiles (`CC_ICC_DIR` overrides the search paths) and tags exported PNG (`iCCP`, before IDAT), JPEG (`ICC_PROFILE` APP2 markers) and WebP (RIFF `ICCP`, with a spec-compliant `VP8X` chunk carrying the ICC flag and canvas size, `ICCP` after `VP8X` — reload-verified against Qt/libwebp) files, including web slices. Tagging is atomic and a missing profile is a no-op
- `ImageImporter` preserves the original embedded ICC bytes; a newly created document recognises the initial working space when possible and the native project persists both `colorSpace` and the profile. Export prefers that original profile, including custom profiles unknown to the host
- When importing into an existing document, supported profiles are converted to the document's working space with `QColorSpace`; the asset is re-encoded as PNG so subsequent decoding sees converted pixels. Unsupported profiles are preserved unchanged, never partially rewritten
- Raster export calls `renderDocument()` off-screen without editor overlays; PDF deliberately instantiates `SoftwareRenderer` to keep vector text/shapes as PDF operators whenever the layer does not require raster compositing
- **Async rendering:** `renderDocumentForExportAsync(doc, scale, transparentBackground, cancelled)` returns `QFuture<AsyncRenderDocumentResult>`. Creates a `.creatorcanvas` snapshot on the caller thread, reloads it in an isolated `QThread`, renders `renderDocumentForExport`, returns `QImage`, `ok`, `error`, `cancelled`. No `Document` or renderer caches cross threads. Cancellation checks before/after snapshot + load + render; cannot cancel inside synchronous render. Concurrent + equality + cancellation + error tests. **Core API; interactive `MainWindow`/`CanvasView` is not yet switched to async.**
- Exporting a clipped layer applies the same mask (`renderSiblingLayers`), so the file matches the screen

`ExportDialog` (`src/ui/exportdialog.{h,cpp}`) is the `File ▸ Export As...` surface: scope control (full canvas vs selected layer), one row of platform preset chips (Original, Instagram, Story/TikTok, YouTube, Twitter/X — each applies format/quality/scale), the output card (format, quality, scale, transparency), a live checkerboard preview and the estimated file size (proxy render scaled by pixel ratio). Translating between languages re-renders the preview in place. JPEG has no alpha: the transparency toggle disables itself and the choice is remembered, restored when an alpha-capable format returns (covered by `test_export_dialog`).

`MiniPaintBridge` (`src/services/minipaintbridge.cpp`) — `Image ▸ Edit in MiniPaint` — is covered by `test_minipaint_bridge`: a stub on `PATH` replays the documented launch contract (argument set, exit codes, output import) without the real editor.

**Social Export Package:** `File ▸ Social Package…` / `MainWindow::exportSocialPackage()` calls `cc::exportSocialPackage`. It renders once and creates six PNG outputs — YouTube thumbnail 1280×720, Instagram square 1080×1080, Instagram portrait 1080×1350, Story/TikTok 1080×1920, X banner 1500×500 and LinkedIn 1200×627 — preserving aspect ratio with transparent padding. `socialExportPresets()` is the single size list; outputs are sanitized, independently checked, atomically written, collision-protected when `overwrite=false`, and individually reported. Registered as `file.exportSocialPackage`, so it is searchable in the command palette and shortcut editor.

**Fast paths:** `File ▸ Save PNG Copy…` (`Ctrl+Shift+E`) exports the whole document as PNG in one file dialog (quality 95, scale 1, transparency on), and the layers-panel context menu keeps the per-layer variant; both confirm in the status bar instead of a modal popup — only real failures raise a `QMessageBox`. `MainWindow::exportImage()` also switched its success message to the status bar, so a routine export never interrupts the flow.

Batch runs over many files at once are driven by `BatchDialog` (UI layer), which reuses the same import/render/export pipeline.

**Web slices** (`exportSliceToImage`): each slice renders the whole document translated so the slice rect fills the output image (`scale` supported, JPEG quality honoured), transparent outside the slice content. The slices panel exports every `SliceKind::Image` slice in one go to a chosen directory.

## 11. Commands and undo/redo

`src/core/history/`:

- `Command` / `CommandStack`
- Typed helpers in `DocumentCommands.h` (layer properties, blend mode, image asset swap, …) and `SelectionCommands.h` (`SetPixelSelectionCommand` — selection is a first-class history citizen: create/clear/invert all undo with `Ctrl+Z`)
- Continuous edits (inspector sliders, live preview) can merge while dragging
- Raster tools commit a new asset + optional transform when the gesture ends

### Resource packs (`services/packstore.{h,cpp}`)

Three packs ship embedded: `starter` (23 items: backgrounds, textures and
ready-made end screens), `texturas` (32 opaque textures) and
`sobreposicoes` (16 alpha overlays). The browser's category filter is built
from `PackStore::categories()` (manifest-driven), overlay thumbnails are
composited over mid-grey so their pattern is visible, and
`MainWindow::applyPackItem()` gives overlays a **Screen** blend mode when
applied to an open document. Encoding choices (JPEG progressive q80 at
1280 px for textures, greyscale+alpha PNG at 900–1100 px for overlays) are
documented in `resources/packs/README.md`.

- Each folder under `resources/packs/` is one pack with a `pack.json` manifest
  (`id`, `version`, `items[].file/key/category`). Everything is embedded via
  `resources/packs.qrc` under `:/packs`; the object is pulled out of the static
  library with an explicit `qInitResources_packs()` (same trick as
  `:/locales`).
- `PackStore::packs()` enumerates the packs by listing `:/packs` with `QDir`,
  so adding files only means listing them in the `.qrc` and the manifest.
- `PackBrowser` (`ui/packbrowser.{h,cpp}`) shows the grid with a category
  filter and emits `itemChosen(resource, naturalSize)`.
  `MainWindow::applyPackItem()` imports the chosen item through the regular
  importer, so the usual colour-space/undo handling applies: with no document
  open the image becomes the canvas at its exact size (the intended
  "background" flow); with a document open it enters as a fitted layer.
- Entry points: the start-screen button, `Layer ▸ Backgrounds & textures...`
  (`Ctrl+B`) and the command palette (`layer.backgrounds`).
- **Starter pack**: 23 items curated from the user's own editing pack
  (`~/Documentos/Pack de ediçao`) — 6 thumbnail backgrounds, 12 textures
  (10 hexagon ramps, vintage paper, dust, film grain) and 3 ready-made YouTube
  end screens — re-encoded at 1600 px (1920 px for the templates), JPEG
  progressive quality 82 or optimised PNG, source metadata stripped:
  **2.9 MB**. Provenance and redistribution notes live in
  `resources/packs/README.md`.
- Covered by `test_pack_store`: manifest/resources consistency (every file
  exists and opens), every label translated in all catalogs, and the browser's
  category filtering.

### Memory guards

- **Undo history budget** (`core/history/CommandStack`) — besides the step
  count, the stack tracks a byte budget (default 512 MB, configurable in
  Settings). `Command::estimatedBytes()` covers the snapshots a command owns
  (pixel selections, transform selections, alpha/vector masks, image-resize
  snapshots); bitmaps referenced by id live in the `AssetStore`, so
  `MainWindow` installs a footprint probe (`AssetStore::approximateBytes()`)
  and the stack closes the account. When the budget is exceeded the oldest
  steps are dropped (never all, so the current step stays undoable) and the
  usual `assetsOrphaned` GC frees what they kept alive.
- **Adaptive render cache** (`rendering/CanvasRenderer`) —
  `cacheBudgetBytes()`/`compositeBudgetBytes()` read `/proc/meminfo` once and
  pick 96/192/256 MB for the per-layer cache and half of that for the
  document composite, instead of a fixed 256 + 96 MB.
- **Autosave** defers when a mouse button is held *or* any modal dialog is
  open.
- **Export dialogs** start at `general/lastExportDir` → project folder →
  home (`MainWindow::initialExportDir`).

## 12. Testing & Verification

**74** registered CTest tests: 73 `cc_add_test` suites plus the optional `minipaint_smoke` (skipped cleanly when no display is available). All Qt tests run with `QT_QPA_PLATFORM=offscreen`. The current suites cover:

1. `test_settings` — preferences persistence
2. `test_i18n` — catalogs, key symmetry, fallback, and a **source scan** that fails if any `t("section", "key")` used in `src/` is missing from either catalog (regression: the status bar showed the raw key `editor.canvas.status.paintHelp`)
3. `test_logging` — log formatting
4. `test_layers` — hierarchy, z-order, clone
5. `test_document` — lifecycle, queries, bounds
6. `test_history` — undo/redo
7. `test_serialization` — round-trip and corrupt archives
8. `test_renderer` — off-screen `renderDocument`, adjustments rendering (levels/curves/channel mixer)
9. `test_newdocument` — presets
10. `test_import` — sniff/decode + SHA-256 on assets
11. `test_transform` — affine math
12. `test_textbox` — wrap box
13. `test_effects` — outline/shadow raster
14. `test_export` — PNG/JPEG (and related) export
15. `test_autosave` — recovery files
16. `test_snap` — guide math
17. `test_image_processing` — filters and raster helpers
18. `test_tools` — modular tool activation, event delegation, and context handling
19. `test_tools_extras` — marquee/gradient/retouch/healing behaviour, undo steps and raster ops
20. `test_ai_quick` — quick AI / canvas-adjacent paths (`canvasview`, AI dialog, mask canvas compiled in)
21. `test_ui_phase1` — start screen, layers panel, theme icons, collapsible sections
22. `test_adjustments` — adjustment engine (levels/curves params, strength blend), non-destructive apply through the command stack (create/link/undo/redo), reuse of a linked layer in one undo step, the destructive bake path, rejection of non-image layers, and the Shadows/Highlights (luminance-weighted), Vignette (edge-weighted) and Channel Mixer (per-channel gain) types
23. `test_photocraft` — pixel selection, layer comps/web-slices round-trip, comp apply/undo/redo and removal, slice creation and single-slice export
24. `test_selection_engine` — magic wand contiguous vs global, feathering, selection combination, and the AI subject-mask → Alpha8 selection conversion (`fromAlphaMask`)
25. `test_layer_render` — per-layer raster rendering
26. `test_hit_alpha` — alpha-aware hit testing
27. `test_canvas_zoom` — fit mode refits on resize, manual zoom is preserved
28. `test_undo_render` — undo/redo render consistency
29. `test_template_textfit` — template text fit rules
30. `test_command_locks` — command stack locking semantics
31. `test_alignment` — layer alignment/distribution
32. `test_layer_operations` — layer add/remove/duplicate
33. `test_canvas_context_menu` — context-menu target resolution per layer type
34. `test_inline_text_editor` — inline text editor initial state and commit
35. `test_export_dialog` — export dialog presets/chips synchronization
36. `test_canvas_gesture_handler` — transform handle computation and hit testing
37. `test_image_presets` — preset filter pixel behaviour
38. `test_mockup_dialog` — mockup dialog state (logo disabled until a source is set)
39. `test_mainwindow_tabs` — selecting a layer keeps the active inspector tab; adjustments dialog request contract (non-destructive by default); adjustments section creates the linked layer; Layer Comps and Web Slices dialogs end-to-end (save/apply/remove, numeric and from-selection slices, real slice export)
40. `test_overlays` — web-slice overlay: nothing drawn without slices, rect + label drawn with slices (clamped inside the view), multiple slices cycle colours and invalid rects are ignored
41. `test_saved_selections` — previous/saved selection state, document/layer-space persistence, resize/rotate and invalid-project rejection
42. `test_layer_clipboard` — empty capture, multi-layer and cross-document asset remapping, adjustment links, group deduplication, undo/redo
43. `test_panels` — Navigator initial thumbnail and document updates; Swatches/ToolOptions colour synchronization
44. `test_canvas_ops` — Canvas Size/Rotate transforms, selections, guides, slices and undo/redo
45. `test_textstyles` — text-style presets
46. `test_canvas_transform` — widget-free viewport transform
47. `test_minipaint_bridge` — external MiniPaint launch contract
48. `test_layer_operations` — grouping/re-parent/multi-parent geometry, flip/shear/rotation and undo/redo (registered earlier in the file)
50. `test_selection_transform` — selection-outline move/scale/rotate, anti-aliasing, explicit spaces and undo/redo
51. `test_image_size` — Nearest/Bilinear/Bicubic resampling, assets/masks, shared/nested layers, snapshots and dialog
52. `test_smart_filters` — non-destructive/destructive filters, render, undo/redo and persistence including linked IDs
53. `test_batch` — robust PNG/PSD input, resize, PNG/PDF/SVG output and overwrite rules
53. `test_dialog_labels` — Image Size and Refine Edge dialogs show translated labels/buttons (no raw i18n keys) in en and pt-BR
54. `minipaint_smoke` — optional MiniPaint OpenGL smoke test

Several UI tests compile the corresponding `src/ui/*.cpp` file directly into the test executable instead of linking `creatorcanvas` (e.g. `test_mainwindow_tabs` compiles `mainwindow.cpp` and its dialog dependencies). When adding a test, keep this pattern and keep the symbols single-defined — a duplicated non-inline definition across translation units is an ODR violation (this bit `HealingTool` once already).

### Smoke test

```bash
QT_QPA_PLATFORM=offscreen CreatorCanvas --smoke-test
```

Checks catalog load, optional ONNX inference, in-memory document, `.creatorcanvas` save/load, thumbnail extract, PNG/JPEG/WebP export, and a headless `MainWindow` load.

### Render benchmark (dev tool)

```bash
QT_QPA_PLATFORM=offscreen CreatorCanvas --render-benchmark
```

Builds a deterministic 1920×1080 document with 40 text layers, renders it five times through `renderDocumentForExport`, and prints per-run timings. Use it to compare renderer changes without relying on wall-clock claims in the README.

### UI snapshot (layout regression)

```bash
QT_QPA_PLATFORM=offscreen CreatorCanvas --ui-snapshot /tmp/shots
```

Renders the editor at 1600×1000, 1280×800, 1024×700, 900×620 and 800×520 for 12 snapshot-listed tools (60 PNGs), plus 2 Settings + 2 PackBrowser + 2 AI snapshots (66 total on a clean output directory). `CanvasTool` has more tools than this hardcoded snapshot list; generate the list from the tool registry for complete coverage. Layout can be reviewed headlessly through the same `MainWindow` the user runs.

### Beginner help (hints)

Three complementary surfaces, all driven by `I18nService` (`editor.hints.*`) and
covered by `test_mainwindow_tabs`:

- **Tool hint** — `CanvasView::toolChanged` → `MainWindow::showToolHint()`
  prints a one-line usage description in the status bar (tool + modifiers).
  Keys: `hints.tool.<name>`.
- **Empty-canvas hint** — a `QLabel#CanvasEmptyHint` child of the canvas
  (transparent to mouse events, centred by
  `MainWindow::positionCanvasEmptyHint()`), shown while the document has no
  root children (`Document::rootGroup()->children.empty()`); hidden by
  `structureChanged` / `enterEditor` / `resizeEvent`.
- **Tips bar** — `QFrame#TipsBar` above the central stack
  (`MainWindow::showBeginnerTipsBar()`), shown on entering the editor until the
  user closes it; the dismissal is persisted in `SettingsService`
  (`general/hintsBarDismissed`) and re-armed only by deleting the key.

The start screen's empty state (no recent projects) adds two link buttons
(`QPushButton#LinkButton`, `start.emptyShortcuts` / `start.emptySamples`) wired
to the shortcut dialog and to the sample projects.

### Guided first run

Three pieces, all opt-out-once and covered by `test_onboarding`:

- **`WelcomeDialog`** (`src/ui/welcomedialog.{h,cpp}`) — shown from `main.cpp`
  before `MainWindow` is built, so the chosen language already labels the whole
  UI; the flag lives in `general/welcomeShown`. Automated startup modes return
  before this point, so headless runs never block on it.
- **`OnboardingTour`** (`src/ui/onboardingtour.{h,cpp}`) — a frameless popup
  parented to the main window, anchored under each target
  (`MainWindow::startOnboardingTour` fills the targets: tool bar, options bar,
  layers dock, quick tool bar). Scheduled once per install
  (`QTimer::singleShot(900)` after the first `attachDocument`); skipped or
  finished sets `general/tourCompleted`, and **Help ▸ Quick tour** clears the
  flag to replay it.
- **`OnboardingPanel`** (`src/ui/onboardingpanel.{h,cpp}`) — a dock rebuilt from
  live state by `MainWindow::updateOnboarding()` (document / layers / selection /
  `general/hasExported`); it hides itself when every step is done and is never
  shown on the start screen or in automated modes.

Status-bar micro-hints complete the set: `hints.selectLayerFirst` (Delete with
nothing selected) and `hints.doubleClickToEditText` (text layer selected).

## 13. Build & distribution

### CMake presets (`CMakePresets.json`)

- `linux-debug` — Debug, Ninja, warnings as errors
- `linux-release` — Release
- `linux-asan` — ASan + UBSan
- `windows-debug` / `windows-release`

### Packaging

- **Linux DEB:** `packaging/linux/build_deb.sh` (Qt ≥ 6.2). Bundles `libonnxruntime` under `lib/creatorcanvas/`.
- **AppImage:** `packaging/linux/build_appimage.sh`
- **Windows portable:** `packaging/windows/build_portable.ps1`
- **Windows NSIS:** `packaging/windows/installer.nsi`
- **CI:** `.github/workflows/release.yml` on version tags

Install rules also stage locales, presets, desktop/AppStream files, and the SVG icon.

**MiniPaint (external editor):** *Image ▸ Edit in MiniPaint* launches `minipaint-standalone`, a Paint-like editor module built **in-tree** from the vendored copy under `3rdparty/minipaint` (SFML 3). `CC_MINIPAINT_SOURCE_DIR` (cache var) selects that tree by default; `-DCC_MINIPAINT_SOURCE_DIR=OFF` skips the build (then `CC_MINIPAINT_BINARY`, a prebuilt executable, or `PATH` discovery applies — without any of them the menu action ships disabled and the startup log records it). A missing SFML only disables the module, never fails the configure. `MiniPaintBridge` (`src/services/minipaintbridge.cpp`) exports the selected layer to a temporary PNG, launches `minipaint-standalone --input <png> --output <png> --tool <name> --brush-size <n> --primary-color <RRGGBBAA> --secondary-color <RRGGBBAA> --title <text>`, and re-imports the result (exit 0 = saved, 2 = cancelled). The editor links SFML 3 dynamically and ships with its `$ORIGIN`-relative rpath: the DEB bundles the `libsfml-*.so.*` files under `lib/creatorcanvas` (same trick as `libonnxruntime`), the Windows portable ZIP copies the `sfml-*.dll` files next to the executable, and the AppImage lets `linuxdeploy` pick them up automatically. CI installs `libsfml-dev` so the module is exercised on every run.

## 14. Roadmap

Already on `main` (do not treat as future work): multi-select, group/align/distribute, grid, safe zones, templates, extra raster tools, modular `cc_tools` architecture, Photoshop-style layer drag-and-drop, clipping masks, perspective mockups, pen (Bézier) tool, batch processing, workspace layouts, customizable shortcuts, the adjustments panel (curves/levels with a non-destructive path), layer comps and web slices with export.

Delivered after `v0.2.2` (in addition to the `v0.2.1`+ list below): clipboard (copy/cut/paste/paste-into-selection, internal layer clipboard + system image), selection channels (save/load persisted in the project, reselect), Edit ▸ Fill/Stroke/Clear, Layer ▸ Duplicate/Merge Down/Rasterize, Canvas Size with anchor and Rotate Canvas (undoable), filter gallery (Blur/Noise/Distort), PDF + SVG export, minimal PSD import (flattened composite, raw/RLE), rulers + persistent guides, Navigator and Swatches panels, status-bar color readout, and the first `MainWindow` split step (`ui/mainwindow_selection.cpp`).

Still ahead:

1. **Split `CanvasView` / `MainWindow`** — in progress: overlays live in `CanvasOverlayRenderer`, handle/hit-testing in `CanvasGestureHandler` (213), the context menu in `CanvasContextMenu` (212), inline text in `InlineTextEditor` (122), zoom/transform/fit in the widget-free `CanvasTransform` (unit-tested by `test_canvas_transform`), and selection/clipboard/filter-apply in `ui/mainwindow_selection.cpp`; `CanvasView` keeps viewport/transform *use*, hit-testing and event orchestration, and `mainwindow.cpp` (~4.5k lines) still needs further incremental cuts with tests.
2. **GPU viewport** — blocked by the environment, not by the code: the `IRenderer` seam exists and both rendering paths are cached (fast path 3.1×, compositing path 4.3×), but a QRhi needs a native surface, which does not exist under `QT_QPA_PLATFORM=offscreen`. Any Vulkan/Direct3D/RHI backend must be written and verified on a machine with a real display before it can ship.
3. **Richer blend modes** — only if compositing moves beyond the current twelve `QPainter` modes.
4. **macOS** — `packaging/macos/build_macos.sh`, `Info.plist`, `macdeployqt`, QtSvg/qtimageformats + ONNX deploy, ad-hoc codesign, DMG; `.github/workflows/macos-packaging.yml`. **No macOS testing/notarization/Developer ID verification on this Linux host.**

Delivered after `v0.2.1` (do not treat as future work): per-layer render cache with the `IRenderer` seam, the adjustments panel with a non-destructive path, live adjustments in the image inspector (advanced mode), layer comps, web slices with preview and export, pen/node editing, numeric transform, Select Subject (AI), Photoshop-style flyout tool slots, the export dialog restructure (preset chips, transparency option, live checkerboard preview), ICC import/project/export preservation, in-place Healing/Retouch strokes and affine-correct marquee selection.

## 15. Conventions

- Conventional Commits (`feat:`, `fix:`, `docs:`, `test:`, `refactor:`, `chore:`) and/or milestone-tagged messages.
- No hardcoded user-visible strings; every catalog shipped with the app (`en`, `pt-BR`, `sv`) gets the key in the same change.
- Include-what-you-use; complete types for `std::unique_ptr` members of `Q_OBJECT` classes.
- Cross-platform paths via `QStandardPaths` / `QDir`. Keep new `#ifdef _WIN32` rare until a `platform/` module exists.
- Qualify `cc::` free functions when a class method of the same name would shadow them.

Logs live under the OS application data directory used by `LogService` / `SettingsService`.

### PerspectiveTransform

`core/geometry/PerspectiveTransform.h` provides `fromQuads`, `fromQuad`, `mapQuad`, `render`. `fromQuads` uses `QTransform::quadToQuad`; invalid/malformed/degenerate quads fail. `render` uses `ImageProcessing::mockupWarp` exact projective + bilinear rendering, returns `MockupWarpResult`, requires four destination corners; output outside source remains transparent. Existing `MockupDialog` perspective warping remains available.

### MacroRecorder + registered macros

`services/MacroRecorder.*` records ordered `MacroStep{actionId, parameters}`; `start`, `stop`, `clear`, `record`, `replay`, `isRecording`, `isReplaying`, `stepCount`. Replay is sequential, stops on first failure, reports `failedStep`, preserves recorded macros, rejects `macro.*`, empty ids, recursive recording/restart; callback receives action id + parameters. Registered command-palette/shortcut actions `macro.start`, `macro.stop`, `macro.replay`, `macro.clear`. **ActionManager integration records `QAction::triggered` ids only**: it does not invent dialog contents or capture parameters consumed inside commands; replay re-triggers actions (dialogs are reopened) and does not verify inner operation success. Safe JSON Scripting is available separately in `services/Scripting.*`; macros themselves are not arbitrary code execution.

### Scripting

`Scripting::parse`, `Scripting::run`, `ScriptRunResult`, `ScriptParseResult`. Safe local JSON macro format, not JavaScript/Python/shell:

```json
{"version":1,"name":"example","steps":[{"action":"edit.copy"},{"action":"edit.paste","parameters":{}}]}
```

Validation requires integer `version=1`, non-empty `steps`, safe registered-style action ids, optional object `parameters`, rejects `macro.*`, malformed JSON, wrong types, invalid steps, `kMaxSteps=10000`, input cap 4 MiB. Runs ordered callbacks, stops on first failure, `failedStep`, error, exception boundary. Registered `macro.runScript`, local `QFileDialog`, UTF-8/local JSON; no online content, arbitrary code execution, dialog-payload inference, conditionals/loops, or script files created. ActionManager replay handler checks action id exists + rejects `macro.*`.

### OCR

`services/OCR.*` `OCR::recognizeText(image, language=eng, timeoutMs=60000)`. Fully offline + no online service.

- **Optional preferred backend:** external local `tesseract` on `PATH`; matching traineddata + languages are not bundled. `isAvailable`, `backendPath`, `validLanguage`. Input is rendered to transparent-flattened white PNG in a `QTemporaryDir`; `QProcess` argument vector; output `<outputbase>.txt`; total timeout; `Ok/Unavailable/Failed`.
- **Bundled offline engine (default when Tesseract is absent):** `services/OfflineOcr.*` + `services/OcrGlyphGrid.h`. Real multi-line OCR without any external process, model download or network: Otsu binarization (with light-on-dark polarity detection), text-line segmentation by horizontal projection, glyph segmentation by vertical projection, word-space detection from the bimodal gap distribution, and per-glyph template matching against pre-rendered glyph bitmaps embedded as the Qt resource `:/ocr/glyphs.bin` (printable ASCII, 4 UI fonts × 3 render sizes × 24×24 4-bit grids ≈ 326 KB, generated by `scripts/generate_ocr_templates.sh` — the app needs no fonts at runtime). Handles proportional/monospace fonts, arbitrary sizes, multiple lines and inverted text. `recognizeText` tries it first, then the strict `recognizeSimpleText` fallback. Measured on clean rendered text: exact on monospace multi-line/digits/caps, ~75–96% char-level (Levenshtein) on mixed proportional text; visually ambiguous pairs (l/I/|, O/0) can still be confused — there is no language model. No accents beyond printable ASCII, no handwriting/scanned-photo OCR.
- **Strict fallback:** `OCR::recognizeSimpleText`. Recognizes one clean line of ASCII letters/digits/spaces in integer-cell Qt Monospace 24 rendering; `cellWidth=QFontMetrics::horizontalAdvance(M)`, `source.height=QFontMetrics::height`, `source.width % cellWidth == 0`; Qt rendered glyph templates.
- No Document mutation. Controlled `QProcess` tests + rendered-text tests (`test_ocr`) verify plumbing and offline matching on clean rendered text, **not real-world OCR accuracy**.

### AIEnhance

`services/AIEnhance.*` optional external backend. `CC_AI_ENHANCE_COMMAND` names an executable or PATH name; contract `command input.png output.png`. `isAvailable`, `backendPath`, `enhance(image, timeoutMs=120000)`. Temporary PNG in/out; `QProcess`; timeout; output exists + valid + output pixels <= `ImageLimits::kMaxPixels`; input pixels checked; `Ok/Unavailable/Failed`. No model or network is bundled. Controlled `cp`/invalid-output tests verify plumbing, **not actual AI quality**.

## 16. Known limitations

- **ICC conversion is import-scoped** — PNG/JPEG/WebP import, native-project persistence and export preserve the source profile; importing into an existing document also converts supported RGB profiles to its working space and re-encodes the asset. There is still no soft-proofing UI, per-layer colour-space editor or display/monitor colour management.
- **Still images only** — no timeline or video export; that is a separate product milestone requiring a specification.
- **Selection-space association is by the caller** — active/saved selections carry `SelectionSpace::{Document,Layer}` and persist in the project, but no `LayerId` is stored. Legacy masks with exactly the document dimensions are inherently ambiguous; the explicit overload resolves new cases. Canvas resize/rotate transforms document-space masks, guides and slices with full undo/redo; layer-space masks stay local to the bitmap.
- **Software compositor** — the renderer has per-layer caches and an `IRenderer` seam, but very large layer trees can still hitch. A real GPU/QRhi path requires validation on a native display.
- **Adjustment commits are non-destructive by default** — the *Adjustments* dialog exposes a "Não-destrutivo (camada de ajuste)" checkbox, checked by default, and `executeApplyAdjustment()` creates/updates an `AdjustmentLayer` that renders at render time (undo/redo as a single command); unchecking it bakes a new raster asset as before. Image layers linked to an adjustment layer can be re-edited live from the image inspector (advanced mode) via `setAdjustmentParameters()`.
- **`Layer` encapsulation** — production mutations are command-driven, including Layer Comp undo notifications, but public fields still make future accidental bypasses possible. Encapsulation is a maintenance follow-up, not a known current UI undo defect.
- **MiniPaint needs SFML 3 at build time** — *Image ▸ Edit in MiniPaint* is built in-tree and packages bundle its SFML runtime. CI installs it on Linux and downloads the SDK on Windows; the Windows portable path still needs validation on a Windows runner, which cannot be reproduced on this Linux host.
- **UI concentration** — `CanvasView`'s overlays, gestures, context menu, inline text and transform are extracted, and selection/clipboard/filter-apply live in `ui/mainwindow_selection.cpp`, but `mainwindow.cpp` (about 4.5k lines) remains the main composition root; export/batch orchestration now live in `ui/exportcoordinator.*` and `ui/batchcoordinator.*`, and the next cuts should be incremental and test-backed.
- **Hybrid vector export** — SVG and PDF preserve vector elements where supported, but images, masks and some compositing/effect paths necessarily remain raster. PDF deliberately uses `SoftwareRenderer` rather than the caching path to avoid rasterizing vector layers through pixmaps. SVG scale changes output dimensions while preserving the document `viewBox`.
- **PSD support is intentionally minimal** — only the flattened composite of 8/16-bit-source grayscale/RGB PSD files, raw or PackBits RLE; output is 8-bit. Layers, PSB, CMYK and other colour modes are rejected safely.
- **Spot Healing source is picked per stroke, not per click** — right-click (or `Shift`+click) sets the healing source point, then clicking heals; locked pixels are still respected. There is no patch-match synthesis (the patch is cloned from the source point).
- **Gradients** — linear, radial, conical and multi-stop ramps are available in the normal inspector; conical is serialized as `"conical"` and older readers fall back to linear.
- **Platform isolation is intentionally small** — production C++ currently has only two `Q_OS_*` branches (MiniPaint executable suffix and ICC search paths); larger platform differences remain in build/packaging scripts. A `platform/` module should be introduced only when those branches actually grow.
- **`Q_OBJECT` + `unique_ptr`** — incomplete type in the header still breaks the generated destructor; include the full type.
- **macOS packaging + CI source implemented; native verification pending** — `packaging/macos`, `macOS Packaging`, `MACOSX_BUNDLE`, `macdeployqt`, QtSvg + qtimageformats, DMG; no macOS runner/native test; no Developer ID + notarization; shipping verification required.
