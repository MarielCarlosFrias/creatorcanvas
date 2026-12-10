# Changelog

All notable changes to CreatorCanvas are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- **11 extended blend modes**: `Hue`, `Saturation`, `Color`, `Luminosity`, `LinearBurn`, `LinearDodge`, `VividLight`, `PinLight`, `HardMix`, `DarkerColor`, `LighterColor` (append-only to `BlendMode`; serialization string cases; blend combo + i18n x3). `rendering/BlendModes.h` per-pixel W3C/Photoshop formulas + alpha compositing + `clipColor`, `setSat`, `setLum`. `composeLayers` routes custom modes through `blendCustomCanvas` against accumulated backdrop; `subtreeNeedsCompositing` forces compositing; `compositionMode` no-op cases. **Clipped layers** now honor blend modes (built-in + custom) - previously clipped output was always source-over. **Renderer cache** fingerprints retain `blendMode`. Unit: `customBlendModesRender`, `customBlendModesSerialization`, `clippedLayersHonorBlendMode`.
- **Per-channel visibility + Rubylith + disabled-mask thumbnail + render-mask output**
  - `CanvasView::m_channelVisibility` bitmask R/G/B/A + `setChannelVisible` / `isChannelVisible`; ChannelsPanel per-channel checkboxes; Composite filtered rendering (disabled channels -> 0; alpha-disabled -> opaque in my simple mapping); sync.
  - `ChannelView::Rubylith`; render document + transparent-red overlay `alpha = 255 - mask value` in layer registration; mask absent/mismatched -> no restriction; overlay matches bitmap. ChannelsPanel `Rubylith` entry + i18n.
  - `LayersPanel::renderMaskThumbnail`; per-image `maskThumbnail` when `alphaMask` non-empty; opaque-gray conversion + checkerboard + dim + slash when `!maskEnabled`; tooltip state + i18n. Rebuilds on mask property changes. (Pre-existing `MASK` badge replaced.)
- **Channels editing (paint into individual channels)** `PaintChannel::Red/Green/Blue/Alpha`, `PaintTool::mousePressChannel/Move/Release`, `paintChannelSegment`; brush paints only target channel (other channels preserved); pen source-over per channel value (black→0/white→255/gray; eraser→white); live preview; one `ModifyImageLayerCommand` Undo per stroke; current pixel selection restricts per-pixel original->painted (+ `applySelectionMask` fallback); `CanvasView::setPaintChannel`; `layer.editChannel` checkable + menu + i18n; paint-into-mask precedence; channel painting targets currently viewed channel. NOT done: per-channel **visibility/solo**, painting into saved-selection channels, true per-channel opacity.
- **Channels panel** (`ui::ChannelsPanel`, `panel.channels`, `ChannelsDock`, own `cc_channelspanel` lib - avoids duplicate MOC in window tests):
  - lists Composite / Red / Green / Blue / Alpha / Mask + **saved selections**; per-entry saved-selection restore (replace); `setCurrentChannel` sync; rebuild on document changes; retranslate.
  - `CanvasView::ChannelView` (`rendering/ChannelView.h`, replaces bool mask view internally; `setMaskView` still maps to `Mask/Composite`; `setChannelView`; `maskView`==`channelView==Mask`); render `Red/Green/Blue/Alpha` per-pixel extraction from composited render into opaque-gray; `Mask` render selected layer mask; `Composite` normal. Checked sync with `viewMask`, `view.quickMask`, `panel.channels`.
- **Quick Mask temporary seed + convert**
  - `view.quickMask` checked + selected image + no `alphaMask` + active pixel selection: **seed mask from selection** (`SelectionOperations::selectionMaskInLayerSpace`; selected=revealed, rest concealed); full-size match; one Undo seed; `maskToSelection` restriction not part of this.
  - `view.quickMask` unchecked + `alphaMask`: **convert mask back to pixel selection** (`maskToSelection`); mask itself is kept (honest minimal variant - no automatic restore of pre-quickmask mask/selection).
- **Paint into mask + View Mask + Quick Mask**
  - `PaintTool` mask-painting mode (`ToolContext::paintIntoMask`, `CanvasView::setPaintIntoMask`): brush paints `alphaMask` (not pixels); **black conceals / white reveals / gray shades**; **eraser reveals**; per-stroke live preview; **one Undo** per stroke restoring previous mask (or no-mask); respects pixel locks + active pixel selection (per-pixel lerp original->painted); `Format_Alpha8` intensity vs Qt alpha + opaque-gray reconstruction handled; `m_originalMask` snapshot + `m_workingImage`.
  - `layer.editMask` checkable + `layer.viewMask` checkable + `view.quickMask` checkable; menu Layer/View; i18n ×3; `syncMaskModes`.
  - `CanvasView::setMaskView` renders only selected layer `alphaMask` (fully-visible white when no mask; opaque-gray conversion; layer->document->device transform + source rect; replaces composited render).
  - Creates full-size mask when absent / reuses matching; renderer only applies matching-size masks.

- **MagicWand** — use `SelectionEngine::magicWand` (antialias + contiguous + per-channel tolerance incl. alpha); add/subtract/intersect (Shift/Alt/Shift+Alt); Document/Layer space conversion; explicit `SelectionSpace::Layer`. P1.
- **Mask extras** — `layer.maskFeather`, `layer.maskDensity`, `layer.maskFromLayerAlpha`; Undoable. P1.
- **Rename** `SelectionOperations::applyMask`→`createMaskFromSelection` + compatibility alias `applyMask`; clarifies clash with `layer.applyMask`. P2.
- **Selection correctness fixes** — `modifySelection` preserves `SelectionSpace`; Marquee uses full `layerToDocumentMatrix` (incl. transformed groups); Marquee add/subtract converts Document/Layer space + size instead of silently no-op; **Shift+Alt = intersect**; feedback + replace fallback on combination mismatch; `SelectionOperations::maskInDocumentSpace`. P0.
- **Layer mask lifecycle** — `layer.invertMask`, `layer.applyMask`, `layer.removeMask`, `layer.maskToSelection`, `layer.disableMask`; `maskEnabled` (renderer + serialization); fix `QImage::invertPixels` `InvertRgb`→manual invert in `Document::invertLayerAlphaMask`. P1.
- **Saved selections** — per-entry Load/Rename/Remove + existing Delete All; **Load Add/Subtract/Intersect** (Document-space + matching size; Load replace always); `Document::renameSavedSelection`, `SelectionState::renameSavedSelection`. P1.
- **Fix pre-existing `m_loadSelectionMenu` registration order**: `aboutToShow` was registered in `connectActionSignals()` before `buildMenus()` created the menu; it would never fire. Registered in `buildMenus`. **Load Selection menu was never rebuilt in production.** Fix.
- **Layer styles** — `layer.copyStyle`, `layer.pasteStyle` (blend + opacity + fill + Blend If + ImageEffects, one Undo). P1.
- **Layer notes** — persisted `Layer::notes`, `Document::setLayerNotes`, `layer.editNotes`. P1.

- **Rendering async core + Scripting + offline OCR + macOS packaging source** — `renderDocumentForExportAsync` snapshot/worker/cancel/`QFuture`; safe JSON `Scripting` + `macro.runScript`; offline integer-cell monospace OCR fallback + optional local Tesseract; `PerspectiveTransform`; `MacroRecorder`; `DataMerge`. macOS `.app`/DMG packaging + workflow + QtSvg/qtimageformats + QtSvg/ONNX; not native-tested; no GPU; no full PSD; no arbitrary Scripting beyond safe JSON; no online service.

- **PerspectiveTransform + MacroRecorder + DataMerge UI + optional OCR/AIEnhance** — `PerspectiveTransform` projective validation/mapping/rendering; ordered macro recording/replay with registered `macro.*`; `DataMergeDialog` + `file.dataMerge`; optional external Tesseract OCR; optional `CC_AI_ENHANCE_COMMAND` AI-enhance backend; tests. Macros capture action ids, not dialog payloads; no arbitrary Scripting; no bundled OCR/AI model; external backends unverified.

- **TemplateVariables + DataMerge** — pure C++/QtCore rendering of `{{field}}` / `{{ field }}` placeholders; RFC-4180 CSV parsing (quoted `""`, embedded commas/newlines, CRLF/CR/LF, UTF-8 BOM, blank lines); strict validation for invalid syntax, missing/unknown fields, duplicate/empty headers, field-count mismatches and per-record errors; no recursive expansion; one output per record; tests. DataMergeDialog UI added separately; no output file is written.

- **Safe SVG import** — sanitized SVG rendering to PNG with intrinsic-size output checks; rejects scripts, DTDs/custom entities, processing instructions, event handlers, external/data references and external CSS URLs; local `#id` references only. Requires QtSvg runtime; dialogs/batch, MIME registration and en/pt-BR/sv labels updated; adversarial tests.

- **Accessibility Checker** — `View ▸ Check Accessibility` / `view.accessibilityCheck`; checks contrast (solid backgrounds), small/faint/empty text, unnamed layers, missing assets, low opacity, off-canvas content. Non-destructive + i18n + tests.
- **Persistent Document Checkpoints** — `Layer ▸ Document Checkpoint…` + `Restore Checkpoint…`; complete named `.creatorcanvas` checkpoint snapshots (layers+assets+masks, ICC, canvas, selections, guides, Layer Comps, Web Slices), persisted in project `documentCheckpoints`, restore as one Undo/Redo step; `CreateDocumentVersionCommand`, `RestoreDocumentVersionCommand`.
- **Content-Aware Fill** — `Edit ▸ Content-Aware Fill…` / `edit.contentAwareFill`; selection-aware local inpainting preserves known pixels, requires masked region + surrounding content, respects image locks + selection spaces, one undo. `ImageProcessing::contentAwareFill`; tests. (Not Photoshop patch-match quality.)
- **Simple Workspace** — `View ▸ Panels ▸ Simple Workspace` / `view.simpleWorkspace`; disables Advanced, keeps canvas + Layers + Image inspector + tools, hides extra panels. Registered in ActionManager + command palette + shortcuts + i18n.
- **Social Export Package** — `File ▸ Social Package…` / `file.exportSocialPackage` creates a six-format social package (YouTube, Instagram square/portrait, Story/TikTok, X, LinkedIn) with independent per-output results, collision protection and atomic PNG writes. `cc::exportSocialPackage`, `socialExportPresets`, `SocialExportResult`.
- **Saved history checkpoint** — `CommandStack::markClean()` / `isClean()`; Save/Save As mark a checkpoint and Undo/Redo/jumping back to it restore `m_modified` instead of leaving the document permanently dirty.
- **I18n checks** — `scripts/check_i18n_hardcoded.py`, a report/strict scanner for likely hardcoded Qt UI strings; Export PDF/SVG, Layers blend modes, Adjustments, Mockup, Layer Comps, Web Slices, `openSampleProjects`, and Social Export keys were added to en/pt-BR/sv.
- **AGENTS.md** — practical repo guide for coding agents and contributors: build/test commands, `--smoke-test`, `--render-benchmark`, `--ui-snapshot`, locale gate, shortcut registration rules, export/batch coordinators, untrusted-input limits and known limitations.
- **Locale CI gate** — `scripts/check_locales.py` validates that all `resources/locales/**/*.json` parse, have the same flattened keys as `en`, and are listed in `resources/locales.qrc`; it runs in CI before Qt setup and locally with `python3 scripts/check_locales.py`.
- **Security policy** — `SECURITY.md` documents supported versions and private vulnerability reporting through GitHub Security Advisories.
- **Focused coordinator tests** — `test_coordinators` covers export path/filter/name rules and batch output paths, missing files, success aggregation and cancellation.
- **Performance smoke budget** — `test_performance_smoke` renders a 1920×1080 document with many layers and fails on pathological regressions instead of trusting an unmeasured "blazing fast" claim.

- **Trim to Content** — Image ▸ Trim to Content removes transparent outer
  margins from the visible composite, repositions layers and preserves
  selections, guides, web slices and undo/redo. Empty or already-trimmed
  documents do not create a history step.

### Added

- **Real offline OCR engine** — `OfflineOcr` (Otsu + line/glyph projection segmentation + embedded pre-rendered glyph templates in `:/ocr/glyphs.bin`, generated by `scripts/generate_ocr_templates.sh`): multi-line, proportional/monospace, any size, light-on-dark; printable ASCII. `OCR::recognizeText` uses it automatically when no local Tesseract is installed. No network, no external process, no trained model; ~75–96% char-level on clean rendered text (ambiguous pairs like l/I/| may confuse — no language model).

### Fixed

- **WebP + ICC round-trip** — `embedIccProfileInWebp` now writes a spec-compliant extended format: a synthetic `VP8X` chunk (ICC flag + canvas size derived from the `VP8`/`VP8L` chunk) when absent, and `ICCP` placed *after* `VP8X` (never before it). Previously the tagged file was rejected by Qt/libwebp on reload (`loadFromData` returned false), failing `test_icc`/`test_batch` whenever the `qtimageformats` WebP plugin was present (CI) — locally those rows skipped, which hid the bug.

### Changed

- **Performance** — reduce `ContentAwareFill` per-iteration allocations with in-place Gauss-Seidel; cache inactive document-tab thumbnails by slot + mtime; reduce repeated tab chrome renders; `Simple Workspace`.
- **AI dialog regression coverage** — `test_ai_quick` now triggers the dialog's Reset action and asserts it reaches `MaskEditCanvas` (`editingDone`), so the Undo/Reset wiring cannot silently regress to a null receiver again. `MaskEditCanvas::clearEdits()` also emits `editingDone()` like `undo()` does.
- **Duplicate Document** — `File ▸ Duplicate Document` (id `file.duplicateDocument`) saves the current document to a temporary `.creatorcanvas`, reloads it, and attaches the copy as an unsaved document, so experiments can be made without touching the original. Covered by `test_shortcuts`.
- **Center on Canvas** — `Layer ▸ Align ▸ Center on Canvas` (`layer.centerOnCanvas`) moves the selected layer so its transformed bounds are centered on the canvas, committed as one undo step via `SetLayerTransformCommand`. Covered by `test_shortcuts`.
- **Per-tab autosave in multi-tab mode** — a dedicated timer persists the active tab's slot while more than one tab is open (the global autosave still covers the single-document case), so unsaved work in background tabs is also protected.
- **Tab bar polish** — each document tab shows a thumbnail icon (live for the active tab, loaded from the slot for the others), plus `Window ▸ Close Other Tabs` and `Window ▸ Close All Tabs` (`window.closeOtherTabs` / `window.closeAllTabs`). Covered by `test_shortcuts`.
- **Open tabs persist across restarts** — `MainWindow` stores `tabs/open` + `tabs/current` in settings (title, file path, slot path, temp flag, modified) and restores the tab bar and active tab on startup; temp slots survive in the OS temp dir until reboot.
- **Document tabs (multi-environment)** — a `QTabBar` above the canvas with `Window ▸ New Tab` (`Ctrl+Shift+T`), `Open in New Tab`, `Close Tab` (`Ctrl+W`) and `Next/Previous Tab` (`Ctrl+PgDown/PgUp`). Switching tabs persists the current document to a per-tab slot (real `.creatorcanvas` or temp file) and reloads the target, so unsaved work is preserved across tabs. Covered by `test_shortcuts`.
- **Zoom to Selection** — `View ▸ Zoom to Selection` (id `view.zoomToSelection`) computes the bounds of the selected layer or the active pixel selection (Document or Layer space), clamps the zoom, and centers the viewport on it. Covered by `test_shortcuts`.
- **Copy Path** — `File ▸ Copy Path` (id `file.copyPath`) copies the current project path, falling back to the last export folder and then home, to the system clipboard using native separators. Covered by `test_shortcuts`.
- **Reveal in File Manager** — `File ▸ Reveal in File Manager` (id `file.revealInFolder`) opens the current project folder, falling back to the last export folder and then home, via the OS file manager. Covered by `test_shortcuts`.
- **New from Clipboard Image** — `File ▸ New from Clipboard Image...` (`Ctrl+Shift+N`, id `file.newFromClipboard`) takes the image currently on the system clipboard and creates a new document at its exact size with that image as the base layer. Enforces the 256 MP safety limit and is covered by `test_shortcuts`.
- **Copy Canvas as Image** — `Edit ▸ Copy Canvas as Image` (`Ctrl+Shift+C`, id `edit.copyImage`) renders the whole document to a transparent PNG and puts it on the system clipboard, so the current design can be pasted straight into chat, social media or another editor. Registered in the shortcut editor and covered by `test_shortcuts`.
- **Render benchmark CLI** — `--render-benchmark` renders a deterministic 1920×1080 / 40-layer document five times and prints per-run timings, so performance claims can be measured instead of asserted.
- **Export/batch contracts centralized** — `ExportCoordinator` now owns initial export dir resolution, quick-PNG settings and filename sanitization; `BatchCoordinator::validateJob()` rejects incomplete batch jobs before starting the progress dialog. Covered by `test_coordinators`.
- **Export filename sanitization** — `ExportCoordinator::sanitizeFileStem()` centralizes the invalid-character cleanup used by document/layer quick exports, trims edge dots/spaces and falls back safely; covered by `test_coordinators`.
- **AI dialog reliability** — the mask canvas is created before the touch-up actions are wired, so Undo/Reset no longer connect to a null receiver and the headless snapshot no longer emits Qt warnings.
- **Responsive layout plan extracted** — the breakpoint math in `MainWindow::updateResponsiveLayout()` is now a pure `computeResponsivePlan(width, height)` in `ui/mainwindowutil.*`, covered by `responsivePlanMatchesBreakpoints` in `test_coordinators`. Pure refactor, same breakpoints.
- **MainWindow helpers extracted** — `withPngSuffix`, `generateThumbnail` and `warnDuplicateShortcuts` moved from an anonymous namespace in `mainwindow.cpp` to `ui/mainwindowutil.*`, compiled once in `cc_ui_coordinators` and covered by `test_coordinators`. Pure move, no behavior change.
- **MainWindow orchestration** — export naming/filter/suffix rules and the raster write thread moved to `ExportCoordinator`; batch output paths, per-file processing, progress and cancellation moved to `BatchCoordinator`. UI behaviour is unchanged, covered by `test_coordinators`.
- **Windows release gate** — the NSIS uninstaller now changes the working directory before recursive removal, and CI treats a silent uninstall that leaves `CreatorCanvas.exe` as a blocking failure instead of publishing it.

- **Non-modal Settings preview** — Apply keeps the reusable dialog open,
  Reset/Cancel discard only pending edits, and grid/snap changes synchronize
  immediately with the canvas and View menu.
- **Responsive raster export** — PNG/JPEG/WebP encoding and writing now run
  on a worker after composition. The status bar shows honest indeterminate
  phase feedback instead of only a wait cursor; quick exports use the same
  path. JPEG output accepts both `.jpg` and `.jpeg` without double suffixes.
- **Export reliability** — image bytes and ICC metadata are prepared before a
  single atomic commit, preserving the previous file on encoding/profile/write
  failure. PNG ICC initialization is thread-safe, slices share the safe writer,
  format matching accepts case variants and the `jpg` alias, and closing the
  window waits for an active worker. Non-finite/non-positive scales and outputs
  above 256 MP are rejected before allocation or opening the destination.
- **Batch raster reliability** — PNG/JPEG/WebP now share the atomic,
  ICC-preserving writer used by the main exporter. Resize without Convert
  Format preserves the detected source format and chooses a matching suffix.
  Resize offers proportional fitting by default or exact dimensions when Keep
  aspect ratio is off. Quality requires an explicit JPEG/WebP conversion
  instead of silently producing PNG or doing nothing.
- **Batch transform operations** — rotate images 90°/180°/270° and flip them
  horizontally or vertically, composable with resize, conversion, ICC
  preservation and atomic output.
- **Settings hardening** — unrelated external changes are no longer overwritten
  by a pending draft. Combos retain at most one custom value, Settings/Export
  labels expose accessible names, and hint text meets contrast requirements.
- **Responsive editor workflow** — First steps and Layers share a tab only when
  vertical space is limited, avoiding overlapping docks. The status-bar zoom is
  now a preset/fit menu and stays synchronized with programmatic zoom changes.
  Export dialogs remember format, quality, scale and the intended transparency
  for the session without reusing a stale layer selection or letting a
  format-forced JPEG/PDF/SVG state overwrite that choice. Quick PNG exports
  always receive a `.png` suffix.
- **Contextual editor controls** — manually hidden Layers stay hidden across
  tools and breakpoints. Numeric transform fields appear only for a selection
  in the Select tool, leaving compact tool options room for Paint size/opacity;
  their labels and accessible names also follow language changes immediately.
- **Clear export/batch contracts** — social presets now describe proportional
  width instead of promising incorrect output dimensions. Batch accepts typed
  output directories, validates inputs visibly and reports aggregated failure
  details instead of returning silently.
- **Honest import contracts** — pickers no longer advertise TIFF without a
  decoder, the unsupported-format message includes PSD, and the main import
  filter is translated like the rest of the dialog.

## [0.3.0] - 2026-11-26

Feature and usability release: command palette, three built-in resource packs
with a searchable browser, four new sample projects, a guided first run
(belcome dialog, quick tour, "First steps" panel, live hints) and the first
memory guards (undo budget, adaptive render cache).

### Added

- **Pack items can declare their blend mode** — `pack.json` now accepts
  `items[].blend` (e.g. `"screen"`), so a pack can ask for a specific
  compositing mode without touching code. The 16 overlays declare `screen`;
  `MainWindow::applyPackItem` reads it via
  `PackStore::itemForResource()` instead of sniffing the file path. Covered by
  `test_pack_blend`.

- **UX polish round** — four small things that make the interface read better:
  - **Named undo/redo** — the tooltip now says *what* will be undone/redone
    ("Undo: Duplicate layer") instead of just "Undo";
  - **Save-state chip** in the status bar ("Saved" / "Unsaved changes") so the
    dirty state is not only an asterisk in the title bar;
  - **Group separators** in the quick-access toolbar (document / history /
    view) so it no longer reads as a soup of icons;
  - **Detail line in the command palette** — the tooltip of the selected
    command is shown before running it (covered by `test_palette_detail`).

- **Proactive idle coach** — 45 s in the editor without touching anything and
  the user gets ONE next-step hint (drag an image / press T when the document
  is empty; Ctrl+K and F1 when it has layers). It never repeats until the next
  interaction (`IdleCoach`, `tests/unit/test_idle_coach.cpp`).
- **One-click PNG export** — `Ctrl+Shift+E` now writes directly when the
  remembered folder still exists and the file is not there yet (confirmed in
  the status bar); otherwise it opens the file dialog as before.

- **Quick Reference (F1)** — a one-page card with the essential shortcuts and
  gestures grouped into Basics / Tools / Organize / Export, translated in
  en/pt-BR/sv and re-translated live on language change
  (`QuickReferenceDialog`, `tests/unit/test_quick_reference.cpp`).

- **Search in the pack browser** — with 71 resources a search field was due;
  it filters by the translated label or the manifest key and composes with the
  category filter. Covered by `test_pack_browser_search`.

- **Memory budget for the undo history** — the stack was limited only by
  step count (100), and each bulky step (pixel selections, masks, image
  resize) keeps a full bitmap, so a 4000×3000 document could retain ~4.8 GB
  before the count limit was reached. `Command` now exposes
  `estimatedBytes()`, the stack enforces `byteBudget` (default **512 MB**,
  configurable in Settings: *Memory budget for history*) and always keeps at
  least one step; `MainWindow` supplies an asset-footprint probe so bitmaps
  living in the `AssetStore` are counted too. Covered by
  `test_history_budget`.
- **Adaptive render-cache budget** — `CanvasRenderer` reads the machine's
  total memory (`/proc/meminfo`) and scales the per-layer cache and the
  composite budget (96/48 MB on 4 GB machines, 192/96 on 8 GB, 256/96 on
  16 GB+) instead of always reserving 256 + 96 MB.
- **Export dialogs remember the last folder** (`general/lastExportDir`),
  falling back to the project folder and then home — no more hunting for the
  destination on every export.

- **Two more resource packs**: `texturas` (32 textures — papers, cracked
  wall, carpet, plastics, topographic and abstract backgrounds, scratches,
  torn papers; JPEG progressive q80 at 1280 px) and `sobreposicoes`
  (16 alpha overlays — six dust/noise and ten grunge; greyscale+alpha PNG at
  900–1100 px, ~44% smaller than RGBA without visible loss). The pack browser
  now builds its category filter from the manifests, so new packs/categories
  need no code change, overlay thumbnails are composited over mid-grey so the
  pattern is visible, and applying an overlay to an open document adds it as a
  covering layer with **Screen** blending. `test_pack_store` covers all 71
  items, every translated label and the filters.

- **Four sample projects built on the Starter Pack** (`exemplos_projetos/09`–`12`,
  generated by `tools/generate_pack_samples.cpp`): a 1280×720 thumbnail on the
  blue-dots background, a 1920×1080 YouTube end screen, a 1080×1350 textured
  Instagram post and a 1500×500 ember banner — all with editable placeholder
  text. They appear as new cards in the start screen's *Practice Scenarios*
  section (titles/descriptions translated in en/pt-BR/sv) and are covered by
  `test_sample_projects`, which loads all twelve samples and checks layers and
  embedded thumbnails.

- **Resource packs** (`resources/packs/`, `services/packstore.{h,cpp}`,
  `ui/packbrowser.{h,cpp}`) — the built-in **Starter Pack** ships 23 curated
  assets from the user's own editing pack and is browsable from the start
  screen, `Layer ▸ Backgrounds & textures...` (`Ctrl+B`) and the command
  palette: 6 thumbnail backgrounds, 12 textures and 3 ready-made YouTube end
  screens. Choosing an item with no document open creates the document at the
  image's exact size (it becomes the canvas); with a document open it is added
  as a fitted layer. The pack is embedded through `resources/packs.qrc`
  (`:/packs`), described by `pack.json` and documented in
  `resources/packs/README.md` (2.9 MB total, JPEG progressive / PNG, no source
  metadata).

- **First-run welcome dialog** (`ui/welcomedialog.{h,cpp}`) — language
  picker plus what the app is for; appears once in the normal startup path
  (never in `--smoke-test`/`--ui-snapshot`), the choice is persisted in
  `general/welcomeShown`.
- **Quick tour** (`ui/onboardingtour.{h,cpp}`) — a four-step guided tour with
  a popup anchored to the tool bar, tool options, layers panel and export
  button. Runs once automatically after the first document settles; can be
  replayed any time from **Help ▸ Quick tour** (which re-arms the flag).
- **"First steps" panel** (`ui/onboardingpanel.{h,cpp}`) — a dock with four
  goals that tick themselves off as the user works (create/open a document,
  add an image or text layer, select and arrange layers, export). It hides
  itself once everything is done, and only shows in the editor.
- **Two more status-bar hints** — pressing Delete with nothing selected now
  explains how to select a layer instead of doing nothing, and selecting a
  text layer mentions that double-click edits the text.

- **Live help for beginners:**
  - a **status-bar hint** per tool (what it does + the modifier keys, e.g.
    "Brush - drag to paint. [ and ] change the brush size");
  - a **centred hint on the empty canvas** ("The canvas is empty — drag an
    image here · press T for text · Ctrl+K finds any command") that disappears
    as soon as the document has layers;
  - a **dismissible tips bar** above the editor on first run ("New to
    CreatorCanvas? Press Ctrl+K…"), dismissed once and never shown again
    (`general/hintsBarDismissed`);
  - two direct links in the start screen's empty state (**See all keyboard
    shortcuts**, **Open an example project**).
- **`Layer ▸ Save Layer as PNG...`** (`Ctrl+Alt+E`) — the per-layer quick
  export that only existed in the layers-panel context menu is now a first-class
  command (searchable, shortcut-configurable).

- **Command palette** (`Ctrl+K`, `Help ▸ Command Palette…`) — incremental search over every
  registered action (menus, tools, shapes, filters, adjustments) with substring
  and subsequence matching, keyboard navigation and `Enter` to run. New
  `CommandPalette` (`src/ui/commandpalette.{h,cpp}`) plus
  `ActionManager::allActions()` / `actionId()`.
- **Every action is now registered** in the shortcut registry — the 8 extra
  shapes, 11 artistic filters, `Select ▸ Modify`, safe zones, layer comps, web
  slices, advanced mode and sample projects were previously absent, so they
  could not be searched, listed or given a shortcut.
- **File ▸ Save PNG Copy…** (`Ctrl+Shift+E`) — one-step PNG export of the whole
  document (single file dialog, fixed quality, status-bar confirmation),
  mirroring the existing per-layer quick export.
- **Advanced mode is now a Settings checkbox** (`Settings ▸ Advanced mode`),
  applying immediately, so the simple/advanced switch is discoverable instead
  of living only in the Window menu.
- New regression suite `test_command_palette` (registry coverage, filtering,
  execution and translation).

### Changed

- **Icons are memoized** — `ThemeIcons` renders each vector icon once into a
  keyed cache instead of re-rendering 3 pixmaps through `QPainter` on every
  call (the layers panel alone re-requested them per row on every refresh).
  Icons now render at 16/32 px, the only sizes the UI asks for.
- **Export confirmations moved to the status bar** (full export, quick exports)
  instead of modal popups; only failures still raise a dialog.
- **Packaging** — the AppImage/DEB scripts hard-link the three identical
  `libonnxruntime` copies (−31 MB of staging) and strip the installed
  binaries; the stale renderer-cache comment in `IRenderer.h` now matches
  `CanvasRenderer.cpp`.

### Fixed

- **Image ▸ Image Size…** resamples image assets and alpha/vector masks with
  Nearest Neighbor, Bilinear or Bicubic. Selections (active, previous and
  saved), guides, slices and nested/shared assets are transformed coherently;
  undo/redo uses snapshots and never resamples cumulatively.
- **Select ▸ Transform Selection…** moves, scales or rotates only the selection
  outline with a preview, explicit Document/Layer space and undo.
- **Smart Filters**: Blur, Motion Blur, Noise, Twirl, Pinch and Ripple now open
  a parameter dialog and create editable, linked `AdjustmentLayer`s by default.
  A destructive option remains available and respects the active selection.
  Adjustment type/parameters and both linked IDs persist in `.creatorcanvas`.
- **Draggable guides** can be pulled from the horizontal/vertical rulers.
- **Batch** now uses the robust image importer (including PSD composites) and
  supports PDF/SVG output in addition to PNG/JPEG/WebP.
- New regression suites: `test_batch`, `test_selection_transform`,
  `test_image_size`, and `test_smart_filters`.

### Fixed

- **Closing a modified document in any automated mode hung the process** —
  `confirmDiscardUnsavedChanges()` opened the modal "save / discard / cancel"
  box even when `suppressStartupInteractions` was set, which exists precisely
  to keep `--smoke-test`, `--ui-snapshot` and the test suites modal-free (the
  constructor comment already promised it). Now it returns immediately, and
  `packOverlayAppliesOnceWithScreenBlend` covers the whole
  browser → import → blend path that exposed it.

- **`Ctrl+B` was bound to two commands** (`View ▸ Tools bar` and the new
  `Layer ▸ Backgrounds & textures…`), so an ambiguous shortcut fired both.
  The pack browser moves to **`Ctrl+Shift+B`**, and `test_shortcuts` now fails
  if any two registered actions ever share a default shortcut again.
- **Applying an overlay could hit the wrong layer** — `applyPackItem`
  adjusted whatever layer was selected instead of the one it had just
  imported, silently rescaling the user's layer. It now tracks the layer the
  importer created (top of the root group before/after), selects it, and only
  then applies the Screen-blend cover transform.

- **Applying a pack item created TWO layers** — `PackBrowser` listened to both
  `itemActivated` and `itemDoubleClicked`, and a double click emits both, so
  the item was imported twice. Only `itemActivated` is connected now (it
  already covers double click and Enter), plus an `m_activated` guard that is
  reset in `showEvent`. Covered by `test_pack_browser_activation`.

- **"First steps" panel was a dead end and barely appeared** — it had no way to
  dismiss it (closing the dock did not persist, and it came back on the next
  document/selection change), its dock title was empty, and
  `enterEditor()` refreshed it *before* switching to the canvas, so on first
  entry it never showed at all. Now the panel has a **Skip for now** button,
  dismissal is persisted (`general/onboardingDismissed`) for both the button
  and the dock's close corner, the title is translated, `enterEditor()`
  switches the stack first, and `showEvent()` re-evaluates the panel (the
  `--ui-snapshot` path shows it only reached the editor before the window was
  shown). Covered by `onboardingPanelDismissPersists` and
  `test_onboarding_dismiss`.

- **Autosave no longer fires under a modal dialog** — besides the existing
  "mouse button held" deferral, an open modal (export, adjustments, AI) also
  postpones the save by 3s, so a routine save never freezes the UI behind a
  dialog or captures a transient state.

- **Handles and scale/rotate gestures now use the full layer-to-document
  transform**, including all parent groups. Previously a layer inside a moved
  or rotated group could render in one place while its handles appeared
  elsewhere; scaling now preserves the opposite anchor in that same space.
  Regressions cover parent rotation and fixed-point preservation.
- **Group pivot is preserved when children move** — `Document::setLayerTransform`
  now compensates the group's `contentBounds` center delta by its linear
  transform, so moving a child no longer cancels the movement through a changing
  group matrix. Handle/hit-test composition now follows the renderer's
  layer × parent order, including rubber-band hit-testing.
- **Selection spaces survive the full workflow** — save/load/reselect/invert,
  undo/redo, Paste Into, asynchronous filters and raster tools preserve the
  explicit space and compose transforms in renderer order.
- **Snap respects groups** — moving/target rectangles include all ancestor
  transforms, the moving subtree is excluded from its own snap targets, and the
  snap delta is converted back to the parent's coordinate space.
- **Clipboard includes linked adjustments automatically**, including nested
  groups, with reciprocal ID remapping and no duplicates.
- **Responsive docks** register Navigator/Swatches after their creation and
  correctly restore their visibility after compact layout cycles.
- **Adjustment links persist**: `sourceLayerId` and `adjustmentLayerId` are
  serialized so Smart Filters remain linked after reopening a project.
- Batch and Workspace Layout dialogs now use the translation catalogs; the GPU
  option is explicitly disabled until a real GPU backend exists.
- **Image Size dialog labels are translated** in en/pt-BR/sv (`common.imageSize.*`
  keys added; previously raw keys like `common.imageSize.width` were shown).
- **Refine Edge is responsive again**: slider changes are debounced (80 ms) and
  the live preview refines a downscaled mask (max 320 px, radii scaled
  accordingly); the accepted result still refines the full-resolution mask.
  Buttons are translated instead of hardcoded Portuguese.

## [0.3.0] - 2026-11-24

Feature and stabilization release: multi-layer clipboard, persistent
selection/canvas operations, hybrid export, new panels, and a systematic
correctness pass over grouping, rendering caches and user workflows.

### Added

- **Clipboard** (`Edit ▸ Copy/Cut/Paste`, Ctrl+C/X/V, plus `Paste Into Selection`,
  Ctrl+Shift+V) — copies the selected layer(s) to an internal clipboard (keeps
  type and styles) and to the system clipboard as a rendered image, so pasting
  works across applications too. Paste inserts as a new layer on top; paste-into
  applies the active selection as an alpha mask. All undoable.
- **Selection channels** — `Select ▸ Save Selection…` stores the active pixel
  selection under a name with explicit Document/Layer space,
  `Select ▸ Load Selection` lists and
  restores them, and `Select ▸ Reselect` (Ctrl+Shift+D) restores the previous
  selection. All selection changes remain single undo steps.
- **Edit ▸ Fill / Stroke / Clear** — paint the foreground colour inside the
  active selection, stroke its outline (adjustable width), or delete its pixels,
  all constrained to the selection mask and committed as one undo step.
- **Layer ▸ Duplicate Layer**, **Merge Down** and **Rasterize Layer** menu
  actions (previously only in context menus): duplicate deep-copies the selected
  layer via `DuplicateLayerCommand`, merge-down reuses `LayerOperations::mergeSelected`
  with a single id, and rasterize renders text/shape/vector/fill/adjustment
  layers into an image layer via `ReplaceLayersWithRasterCommand`.
- **Image ▸ Canvas Size…** (width/height + 3×3 anchor) and
  **Image ▸ Rotate Canvas** (90° CW/CCW, 180°) — new `Document::setCanvasSize()`
  / `Document::rotateCanvas()` with the `canvasSizeChanged` signal and the
  undoable `ResizeCanvasCommand` / `RotateCanvasCommand`. Canvas rotation only
  transforms root-level layers (group transforms cascade to children, avoiding
  double rotation).
- **Tests**: `test_saved_selections` (previous-selection tracking, reselect
  through the history stack, saved-selection CRUD) and `test_canvas_ops`
  (canvas resize with anchor offset, 90°/180° rotation math, undo/redo of both
  commands, group double-rotation guard), plus merge-down and single-layer
  rasterize cases in `test_layer_operations`.
- **Saved selections persist** in `.creatorcanvas` projects (optional
  `savedSelections` key + `selections/<id>.png` ZIP entries; old readers ignore
  them, invalid entries are skipped on load). Same round-trip test coverage.
- **Filter gallery**: `Filter ▸ Blur` (Gaussian, Motion with angle/length),
  `Filter ▸ Noise` (Add Noise, 0–100%, mono option), `Filter ▸ Distort`
  (Twirl/Pinch/Ripple, inverse-mapped warps) — new `ImageProcessing` functions
  with deterministic tests; applied to the active image layer respecting
  locks and the active selection, committed as one undo step.
- **Export PDF and SVG** — `exportDocumentToPdf()` (QPdfWriter through the
  vector-capable software path) and `exportDocumentToSvg()` (shapes/vector/text as real SVG
  elements via QXmlStreamWriter; images and complex shapes embedded as PNG;
  gradients, blend modes, opacity and transforms mapped). Both added to the
  export dialog format combo (layer-only scope disabled for them).
- **PSD import (minimal, safe)** — `decodePsdComposite()` reads the flattened
  8/16-bit grayscale/RGB composite, raw or PackBits RLE, with strict
  bounds-checked parsing and pixel caps; re-encoded to PNG for the AssetStore.
  PSB/CMYK/layers are rejected with a clear error.
- **Rulers and guides** — `View ▸ Show Rulers` (overlay rulers with 10/100 px
  ticks), `View ▸ Guides` (show/new/clear; guides are document data, serialized
  in the project and drawn as cyan dashed overlay lines).
- **Info in the status bar** — cursor position now also shows the hex color and
  alpha of the pixel under the cursor on the active image layer.
- **Navigator and Swatches panels** — new docks (`Window ▸ Navigator /
  Swatches`): Navigator shows a live thumbnail with the viewport rectangle and
  click/drag-to-pan; Swatches is a persisted color palette (click to set the
  paint color, "+" adds the current color, right-click removes).
- **Refactor**: selection/clipboard/filter-apply methods moved from
  `mainwindow.cpp` to `ui/mainwindow_selection.cpp` (pure code move, no behavior
  change) — first incremental step of the documented MainWindow split.

### Fixed

- **Slow canvas after applying a linked adjustment** — image layers with an
  `adjustmentLayerId` are excluded from the layer pixmap cache, so the
  adjustment was re-applied per pixel on EVERY repaint. The adjusted result is
  now cached on the layer itself (`adjustedRenderCache`), keyed by the input
  bitmap cacheKey plus a hash of the adjustment state (kind/opacity/parameters),
  so it only recomputes when something actually changed. Benchmark on a
  2000×1500 layer with Vignette: first render 1054 ms → subsequent repaints
  4.5 ms (~235×). Covered by `linkedAdjustmentRendersAndInvalidatesOnParamChange`
  in `test_renderer` (cache hit is stable, param change invalidates correctly).
- **Adjustments dialog preview** is now debounced (60 ms) while dragging
  sliders, instead of re-running the per-pixel preview + histogram on every
  step; the applied result is unaffected (`accept()` recollects parameters).
- **Linked adjustment layers were applied twice** (once at the image level in
  `drawLayer`, again at the tree level in `composeLayers`, because any visible
  adjustment layer forced the compositing path) — the bench showed gray 100 +
  brightness 50 rendering as 255 instead of 228. Now linked adjustments
  (`sourceLayerId` set) are skipped in the compositing path and no longer force
  it (`subtreeNeedsCompositing`), so they apply exactly once.
- **Frozen UI while dragging layers with adjustments in the stack** — the
  compositing path re-ran every adjustment per pixel over the full canvas on
  every interactive frame (revision changes per frame, so the composite cache
  never hit). Linked adjustments now take the fast path entirely, and the
  compositing path renders interactive frames into a downscaled buffer
  (≤1200 px, not cached). Benchmark on 1280×825 with 2 images + 2 linked
  vignette adjustments: drag frame 125–166 ms → **7.95 ms**, idle repaint
  0.9 ms.
- **Linked adjustment layers now affect only their image** — previously a
  linked adjustment was also applied to the whole accumulated stack in
  `composeLayers` (so every image below changed too). Tree-level application
  now skips linked adjustments, and hiding the adjustment layer removes its
  effect (visibility is part of the adjustment cache key). Regression tests:
  `linkedAdjustmentAffectsOnlyItsImage`, `unlinkedAdjustmentAffectsAllBelow`.

### Fixed

- **Grouping moved the content to the top-left corner** — a new group was
  created with `transform.position = (0,0)`, and the group matrix
  `T(pos)·T(-contentCenter)` shifted everything by `-center`. Fixed by keeping
  the invariant "group matrix = identity" (`position = content center in parent
  space`): `GroupLayersCommand` recenters the new group,
  `ReorderLayerCommand` converts the moved layer into the group's local space
  (`G⁻¹·M`) and keeps the target group's matrix unchanged when its bounds grow,
  and `UngroupLayersCommand` bakes the group matrix into the children
  (`G·M`) so moving a group then ungrouping preserves positions. Render-verified
  (`groupKeepsVisualPosition`, `reorderIntoGroupKeepsPositions`,
  `ungroupAfterMovingGroupKeepsPositions` in `test_layer_operations`).
- **Legacy projects with misplaced groups are migrated on load** — projects
  saved before the group fix stored groups with `position=(0,0)` (which made
  the group matrix shift content to the top-left corner). The project reader
  now detects exactly that signature (default rotation/scale/shear and
  `position==(0,0)`) and recenters the group, so old `.creatorcanvas` files —
  including autosave recovery files — open with content in place. Test:
  `legacyProjectGroupIsMigratedOnLoad`. The history-less `groupSelected`
  fallback also recenters the new group now.
- **Selection/project coherence** — active and saved selections now carry an
  explicit Document/Layer space; Canvas Size/Rotate transforms masks, guides and
  web slices with full undo/redo. Invalid document-space state is rejected
  before saving, while legacy projects remain readable.
- **Nested group transforms** — root↔group, group↔group and multi-parent
  grouping preserve complete affine matrices, including flip and shear, with
  invalid/cyclic reorders rejected before mutation.
- **Renderer cache correctness** — cached blits reapply blend modes, composite
  byte accounting/eviction is bounded, and outline/drop-shadow use masked pixels
  with source-aware cache keys. `renderSiblingLayers` uses the correct clipping
  base, and one document fingerprint is computed per render call.
- **Clipboard hardening** — multi-layer and cross-document asset remapping,
  correct adjustment/text-path links, no accidental masking on empty paste, and
  stale internal snapshots never override newer external clipboard content.
- **Export fixes** — SVG no longer applies transforms twice, scale reaches the
  backend, PDF uses the vector-capable software path, and PSD 16-bit PackBits is
  decoded correctly. Export controls now match actual format behavior.
- **Filter/UI fixes** — cancellation is consistent, mono Noise is available,
  selection size mismatches no longer apply a filter globally, and heavy filters
  run asynchronously with stale-result protection.
- **Navigator/Swatches/docks** — initial thumbnail construction, colour
  synchronization, responsive visibility, translated titles and safe teardown.

## [0.2.2] - 2026-11-20

Stabilization release: reliable image adjustments and canvas zoom, resilient
ONNX Runtime packaging, MiniPaint integration fixes, and cross-platform CI
hardening.

### Added

- **MiniPaint integration (`Image ▸ Edit in MiniPaint`)** — the Paint-like
  editor module is vendored under `3rdparty/minipaint`, built in-tree and
  shipped beside `CreatorCanvas` (DEB, AppImage and the Windows portable ZIP
  now all include it, with its SFML 3 runtime). The bridge is non-blocking
  (the interface stays responsive while the editor is open) and logs the
  phase timings.
- **Export dialog** rework — one row of platform preset chips replaces the
  duplicated dropdown, transparency toggle preserved across format changes,
  live checkerboard preview, translated dimension/size labels.
- **Export transparency** (`transparentBackground`) honoured by
  `exportDocumentToImage()` / `exportLayerToImage()`; JPEG stays opaque.
- **ICC preservation and export tagging** — PNG/JPEG/WebP imports preserve
  their original profile through the native project and back into exported
  documents, layers and web slices. System-profile fallback supports common
  ICC/ICM names; tagging is atomic, strict on malformed payloads and a
  graceful no-op when no profile is available. Imports into an existing
  document convert supported RGB profiles to its working space with
  `QColorSpace` and losslessly re-encode the converted asset.
- **Tests**: MiniPaint launch contract (`test_minipaint_bridge`), export
  transparency behaviour (`test_export_dialog`), the MiniPaint module's
  own smoke/regression suite (`minipaint_smoke`, skips without a display),
  the widget-free viewport (`test_canvas_transform`) and ICC round trips
  (`test_icc`).
- **Photoshop-style flyout tool slots** — 9 consolidated slots in the toolbar.
- Pixel grid at ultra-high zoom; auto-save deferred while the mouse is busy.

### Changed

- **MiniPaint drawing performance** — incremental compositing during strokes
  (~210× cheaper per pointer event at 1920×1080, two layers) and redraw only
  when something changes instead of a constant 60 fps UI loop.
- AppStream metadata validates (`<p>`-wrapped release descriptions) and is
  installed under its component ID; the AppImage version is read from
  `project()` instead of `cmake_minimum_required`.
- `LayerOperations` moved from `core/operations` to `services`.
- `CanvasView`'s zoom/pan/fit block extracted into the widget-free
  `CanvasTransform` unit (`src/ui/canvastransform.{h,cpp}`), covered by
  `test_canvas_transform`.
- **Healing/Retouch performance** — one stable snapshot/detach per stroke,
  in-place premultiplied processing and patch-only preview restoration
  replace full-layer copies on every pointer event. Tests prove output
  remains pixel-identical for all six retouch modes and healing.
- **Multi-stop and conical gradients** are now available in the normal
  shape inspector, not only in advanced mode.

### Fixed

- Export estimated size and dimension labels were hardcoded English and now
  use the translation catalogs.
- `MiniPaintBridge` no longer freezes the application or spins a wait cursor
  while the external editor is open, and refuses to start a second session.
- Duplicated scale entries accumulating in the export dialog's scale combo.
- MacOS-safe handling of a disabled transparency toggle (state preserved
  across JPEG round-trips).
- Marquee selection on rotated/sheared image layers now follows the actual
  document-space shape instead of collapsing to an axis-aligned bbox.
- Layer Comp undo restores properties through `Document` setters and emits
  the required change notifications instead of assigning fields silently.

## [0.2.1] - 2026-11-04

M21–M23 feature work and hardening: clipping masks (also inside groups),
perspective mockups with a free-form mode, pen (Bézier) tool,
marquee/gradient/retouch/healing tools, batch processing, workspace layouts,
customizable shortcuts, scanline flood fill and magic wand, and DEB/NSIS
packaging fixes.

## [0.2.0] - 2026-09-08

Phase 2 release: AI background removal, raster tools (Crop, Scissors, Wand,
Clone Stamp), Paint & Flood Fill brushes, text gradients, 3D tilt
perspective, and color adjustments.

## [0.1.0] - 2026-08-26

Initial release: layers, image import, text, shapes, presets, undo/redo,
export.

[Unreleased]: https://github.com/MarielCarlosFrias/creatorcanvas/compare/v0.3.0...HEAD
[0.3.0]: https://github.com/MarielCarlosFrias/creatorcanvas/releases/tag/v0.3.0
[0.2.2]: https://github.com/MarielCarlosFrias/creatorcanvas/releases/tag/v0.2.2
[0.2.1]: https://github.com/MarielCarlosFrias/creatorcanvas/releases/tag/v0.2.1
[0.2.0]: https://github.com/MarielCarlosFrias/creatorcanvas/releases/tag/v0.2.0
[0.1.0]: https://github.com/MarielCarlosFrias/creatorcanvas/releases/tag/v0.1.0
