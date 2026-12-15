# Product

<!-- impeccable:product-schema 1 -->

## Platform

desktop

<!-- Native Qt desktop application (Windows + Linux). The impeccable
     platform enum (web/ios/android/adaptive) has no desktop value;
     "desktop" is recorded literally instead of misclassifying the
     product as web. -->

## Users

Primary: Portuguese-speaking content creators (YouTubers, streamers and
social-first creators) who every week produce thumbnails, posts, stories,
banners and marketing assets and need them publishable in minutes.
Secondary: designers and freelancers who want a lighter layer-based editor
for occasional work, and hobbyists making social graphics.

## Product Purpose

CreatorCanvas is a fast, layer-based, non-destructive graphics editor
tailored for content creators. It exists so a creator can go from blank
canvas (or a ready-made template) to a publishable asset without learning a
print-prepress suite or uploading work to a cloud service. Success means
finished, high-impact assets for YouTube, Instagram, TikTok, LinkedIn and
X — produced locally, in minutes.

## Positioning

Free (MIT), offline-first and zero lock-in: local ONNX background removal
with no account, cloud or subscription; projects stored as
`.creatorcanvas` files (ZIP of PNG assets plus readable JSON manifests)
that nobody else's format can hold hostage. Native pt-BR interface
(en/pt-BR/sv catalogs) and creator-culture assets (thumbnail elements,
stickers, overlays) built in, rather than translated in as an afterthought.

## Operating Context

Desktop application on Windows (NSIS) and Linux (AppImage/DEB); macOS is
not a supported distribution target yet. Work happens in single documents
with multiple tabs, autosave and crash recovery, a command palette, and
format-first templates with platform safe zones. Built-in packs supply
backgrounds, textures, overlays and stickers from inside the app.

## Capabilities and Constraints

- C++20 / Qt 6 desktop app; software renderer with caches (no GPU-accelerated
  viewport yet); render/composite caches adapt to available RAM.
- Layer engine: images, text (incl. vertical), shapes, vectors, frames,
  adjustment layers, layer effects, clipping masks, Smart Objects with
  in-app source editing, history snapshots, content-aware scale, AI
  background removal (local ONNX, optional user-supplied models).
- Exports: PNG/JPEG/WebP/PDF/SVG plus batch export; project files and
  images are untrusted input — loaders enforce zip-bomb, path-traversal,
  hash and megapixel limits that must be preserved.
- Every user-visible string goes through the i18n catalogs (en, pt-BR, sv);
  no locale may lag behind the reference catalog.
- `mainwindow.cpp` stays large by history; refactors are incremental and
  test-backed, not big rewrites.

## Brand Commitments

Name: CreatorCanvas. License: MIT. Voice: direct, creator-friendly,
pt-BR first-class (not a translation of an English product). Assets and
examples speak the language of video thumbnails and social content
(memes, stickers, end screens) because that is the user's daily material.

## Evidence on Hand

- Product documentation: `README.md`, `DOCUMENTATION.md`, `CONTRIBUTING.md`.
- Real screenshots of the editor, start screen and templates in
  `docs/images/`; reproducible UI snapshots via `--ui-snapshot`.
- 143 built-in pack assets (backgrounds, textures, overlays, stickers) in
  `resources/packs/`, templates and sample projects in the app.
- 82 automated test suites (`ctest`) including renderer, tools, panels and
  hardening/security regression tests.
- No testimonials, case studies or press coverage on hand — do not invent any.

## Product Principles

1. **Offline and yours** — no account, cloud or subscription sits between
   the creator and their files; the project format stays open and readable.
2. **Minutes to publish** — every workflow is judged by time-to-finished-asset
   for thumbnails and social posts, not by feature count.
3. **Native language, native culture** — pt-BR is a first-class citizen and
   the bundled assets/templates speak creator, not corporate, visual language.
4. **Stability over novelty** — autosave, crash recovery, one-undo-step
   gestures and hardened file loaders protect work in progress.
5. **Light on modest hardware** — instant startup and adaptive caches;
   heavyweight dependencies need explicit justification.

## Accessibility & Inclusion

Established today: full keyboard operation (actions registered for the
command palette and shortcut editor, tools reachable without a mouse),
trilingual UI, and responsive compact layouts with auto-hiding docks at
small widths. No formal WCAG conformance level is claimed yet — record it
as undecided rather than asserted.
