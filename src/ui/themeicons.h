#pragma once

#include <QIcon>
#include <QPixmap>
#include <QColor>
#include <QSize>

namespace cc {

/// Produces clean, crisp vector-drawn icons for CreatorCanvas UI:
/// - Main toolbar actions
/// - Layers panel (visibility, lock, type badges, actions)
/// - Start screen brand badges and action buttons
class ThemeIcons
{
public:
    static void setDarkMode(bool dark);
    static bool isDarkMode();
    static QColor defaultIconColor();

    // --- Tools ---
    static QIcon toolSelect(const QColor& color = QColor());
    static QIcon toolCrop(const QColor& color = QColor());
    static QIcon toolScissors(const QColor& color = QColor());
    static QIcon toolWand(const QColor& color = QColor());
    static QIcon toolPen(const QColor& color = QColor());
    static QIcon toolClone(const QColor& color = QColor());
    static QIcon toolPaint(const QColor& color = QColor());
    static QIcon toolFlood(const QColor& color = QColor());
    static QIcon toolEyedropper(const QColor& color = QColor());
    static QIcon toolText(const QColor& color = QColor());
    static QIcon toolMarquee(const QColor& color = QColor());
    static QIcon toolLasso(const QColor& color = QColor());
    static QIcon toolGradient(const QColor& color = QColor());
    static QIcon toolRetouch(const QColor& color = QColor());
    static QIcon toolHealing(const QColor& color = QColor());
    static QIcon toolShape(const QColor& color = QColor());
    static QIcon toolVectorNodes(const QColor& color = QColor());
    static QIcon toolQuickSelect(const QColor& color = QColor());
    static QIcon toolHand(const QColor& color = QColor());
    static QIcon toolZoom(const QColor& color = QColor());
    static QIcon toolHistoryBrush(const QColor& color = QColor());
    static QIcon toolTypeMask(const QColor& color = QColor());
    static QIcon toolFrame(const QColor& color = QColor());
    static QIcon toolLiquify(const QColor& color = QColor());

    // --- Layer Controls ---
    static QIcon layerVisibility(bool visible);
    static QIcon layerLock(bool locked);
    static QIcon layerTypeText();
    static QIcon layerTypeImage();
    static QIcon layerTypeShape();
    static QIcon layerTypePaint();
    static QIcon layerTypeGroup();
    static QIcon layerTypeAdjustment();

    // --- Granular Locks & Mask ---
    static QIcon iconClipMask(const QColor& color = QColor());
    static QIcon iconLockTransparency(const QColor& color = QColor());
    static QIcon iconLockPixels(const QColor& color = QColor());
    static QIcon iconLockPosition(const QColor& color = QColor());
    static QIcon iconLockAll(const QColor& color = QColor());

    // --- Chevrons & UI ---
    static QIcon iconChevronDown(const QColor& color = QColor());
    static QIcon iconChevronRight(const QColor& color = QColor());

    // --- Actions ---
    static QIcon actionAdd();
    static QIcon actionDuplicate();
    static QIcon actionDelete();
    static QIcon actionMoveUp();
    static QIcon actionMoveDown();

    // --- Start Screen & Brands ---
    static QIcon actionNewDocument(const QColor& color = QColor());
    static QIcon actionOpenFolder(const QColor& color = QColor());
    static QPixmap brandYoutube(int size = 28);
    static QPixmap brandInstagram(int size = 28);
    static QPixmap brandTiktok(int size = 28);
    static QPixmap brandBanner(int size = 28);
    static QPixmap brandCustom(int size = 28);

    // --- App Icon ---
    static QIcon appIcon();

    // --- File Actions ---
    static QIcon actionSave(const QColor& color = QColor());
    static QIcon actionSaveAs(const QColor& color = QColor());
    static QIcon actionImport(const QColor& color = QColor());
    static QIcon actionExport(const QColor& color = QColor());
    static QIcon actionQuit(const QColor& color = QColor());

    // --- Edit & History Actions ---
    static QIcon actionUndo(const QColor& color = QColor());
    static QIcon actionRedo(const QColor& color = QColor());
    static QIcon actionHistory(const QColor& color = QColor());

    // --- View & Zoom Actions ---
    static QIcon actionZoomIn(const QColor& color = QColor());
    static QIcon actionZoomOut(const QColor& color = QColor());
    static QIcon actionZoomFit(const QColor& color = QColor());
    static QIcon actionGrid(const QColor& color = QColor());
    static QIcon actionSnap(const QColor& color = QColor());

    // --- Transform & Alignment Actions ---
    static QIcon actionFlipH(const QColor& color = QColor());
    static QIcon actionFlipV(const QColor& color = QColor());
    static QIcon actionRotateLeft(const QColor& color = QColor());
    static QIcon actionRotateRight(const QColor& color = QColor());
    static QIcon actionAlignLeft(const QColor& color = QColor());
    static QIcon actionAlignCenter(const QColor& color = QColor());
    static QIcon actionAlignRight(const QColor& color = QColor());
    static QIcon actionAlignTop(const QColor& color = QColor());
    static QIcon actionAlignMiddle(const QColor& color = QColor());
    static QIcon actionAlignBottom(const QColor& color = QColor());
    static QIcon actionDistributeH(const QColor& color = QColor());
    static QIcon actionDistributeV(const QColor& color = QColor());

    // --- Dialog & UI Controls ---
    static QIcon actionSettings(const QColor& color = QColor());
    static QIcon actionAbout(const QColor& color = QColor());
    static QIcon actionCheck(const QColor& color = QColor(255, 255, 255));
    static QIcon actionCancel(const QColor& color = QColor());

    // --- Clipboard & Edit ---
    static QIcon actionCopy(const QColor& color = QColor());
    static QIcon actionCut(const QColor& color = QColor());
    static QIcon actionPaste(const QColor& color = QColor());
    static QIcon actionPasteInto(const QColor& color = QColor());

    // --- Selection & Masking ---
    static QIcon actionSelectAll(const QColor& color = QColor());
    static QIcon actionDeselect(const QColor& color = QColor());
    static QIcon actionInvertSelection(const QColor& color = QColor());
    static QIcon actionFillSelection(const QColor& color = QColor());
    static QIcon actionStrokeSelection(const QColor& color = QColor());
    static QIcon actionClearSelection(const QColor& color = QColor());
    static QIcon actionMask(const QColor& color = QColor());
    static QIcon actionRefineEdge(const QColor& color = QColor());
    static QIcon actionColorRange(const QColor& color = QColor());
    static QIcon actionModifySelection(const QColor& color = QColor());

    // --- Layer Ordering & Merge ---
    static QIcon actionBringToFront(const QColor& color = QColor());
    static QIcon actionSendToBack(const QColor& color = QColor());
    static QIcon actionBringForward(const QColor& color = QColor());
    static QIcon actionSendBackward(const QColor& color = QColor());
    static QIcon actionMergeLayers(const QColor& color = QColor());
    static QIcon actionFlatten(const QColor& color = QColor());

    // --- Canvas & Image Ops ---
    static QIcon actionImageSize(const QColor& color = QColor());
    static QIcon actionCanvasSize(const QColor& color = QColor());
    static QIcon actionTrim(const QColor& color = QColor());
    static QIcon actionRulers(const QColor& color = QColor());
    static QIcon actionGuides(const QColor& color = QColor());
    static QIcon actionSafeZones(const QColor& color = QColor());

    // --- AI, Mockup & Effects ---
    static QIcon actionSparklesAi(const QColor& color = QColor());
    static QIcon actionMagicQuick(const QColor& color = QColor());
    static QIcon actionMockup(const QColor& color = QColor());
    static QIcon actionAdjustments(const QColor& color = QColor());
    static QIcon actionEffectsFx(const QColor& color = QColor());
    static QIcon actionSliders(const QColor& color = QColor());

    // --- Panels, Tabs & Productivity ---
    static QIcon actionLayers(const QColor& color = QColor());
    static QIcon actionInspector(const QColor& color = QColor());
    static QIcon actionNavigator(const QColor& color = QColor());
    static QIcon actionSwatches(const QColor& color = QColor());
    static QIcon actionCommandPalette(const QColor& color = QColor());
    static QIcon actionKeyboard(const QColor& color = QColor());
    static QIcon actionLayerComps(const QColor& color = QColor());
    static QIcon actionWebSlices(const QColor& color = QColor());
    static QIcon actionBatch(const QColor& color = QColor());
    static QIcon actionHelp(const QColor& color = QColor());

    // --- Empty state illustration ---
    static QPixmap emptyProjectsPlaceholder(int width = 72, int height = 72);
};

} // namespace cc
