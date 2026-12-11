#include "ui/canvascontextmenu.h"
#include "ui/canvasview.h"
#include "ui/themeicons.h"

#include <QMenu>
#include <QAction>

#include "core/Document.h"
#include "core/history/CommandStack.h"
#include "core/layers/Layer.h"
#include "core/commands/LayerStructureCommands.h"
#include "core/commands/LayerPropertyCommands.h"
#include "core/commands/SelectionCommands.h"
#include "core/selection/SelectionOperations.h"
#include "localization/i18nservice.h"

namespace cc {
namespace CanvasContextMenu {

struct MenuActions {
    QAction* duplicateAction = nullptr;
    QAction* deleteAction = nullptr;
    QAction* frontAction = nullptr;
    QAction* backAction = nullptr;
    QAction* flipHAction = nullptr;
    QAction* flipVAction = nullptr;
    QAction* centerAction = nullptr;
    QAction* lockAction = nullptr;
    QAction* removeBgAiDialogAction = nullptr;
    QAction* removeBgAiQuickAction = nullptr;
    QAction* selectSubjectAiAction = nullptr;
    QAction* maskInsideAction = nullptr;
    QAction* maskOutsideAction = nullptr;
    QAction* copySelectionAction = nullptr;
    QAction* cutSelectionAction = nullptr;
    QAction* invertSelectionAction = nullptr;
    QAction* clearSelectionAction = nullptr;
};

static MenuActions populateMenu(QMenu* menu,
                                const Document& document,
                                const Layer* layer,
                                I18nService* i18n)
{
    MenuActions a;
    if (!layer || !menu)
        return a;

    const QString duplicateText = i18n ? i18n->t("common", "panel.duplicate") : QStringLiteral("Duplicate");
    const QString deleteText = i18n ? i18n->t("common", "panel.delete") : QStringLiteral("Delete");
    const QString frontText = i18n ? i18n->t("common", "panel.front") : QStringLiteral("Bring to Front");
    const QString backText = i18n ? i18n->t("common", "panel.back") : QStringLiteral("Send to Back");
    const QString flipHText = i18n ? i18n->t("common", "menu.layer.flipH") : QStringLiteral("Flip Horizontal");
    const QString flipVText = i18n ? i18n->t("common", "menu.layer.flipV") : QStringLiteral("Flip Vertical");
    const QString centerText = i18n ? i18n->t("common", "menu.layer.align.centerBoth") : QStringLiteral("Center on Canvas");
    const bool isCurrentlyLocked = layer->locked || layer->locks.all;
    const QString lockText = isCurrentlyLocked
        ? (i18n ? i18n->t("common", "panel.unlock") : QStringLiteral("Unlock"))
        : (i18n ? i18n->t("common", "panel.lock") : QStringLiteral("Lock"));

    a.duplicateAction = menu->addAction(ThemeIcons::actionDuplicate(), duplicateText);
    a.deleteAction = menu->addAction(ThemeIcons::actionDelete(), deleteText);
    menu->addSeparator();
    a.frontAction = menu->addAction(ThemeIcons::actionBringToFront(), frontText);
    a.backAction = menu->addAction(ThemeIcons::actionSendToBack(), backText);
    menu->addSeparator();
    a.flipHAction = menu->addAction(ThemeIcons::actionFlipH(), flipHText);
    a.flipVAction = menu->addAction(ThemeIcons::actionFlipV(), flipVText);
    a.centerAction = menu->addAction(ThemeIcons::actionAlignCenter(), centerText);
    menu->addSeparator();
    a.lockAction = menu->addAction(ThemeIcons::layerLock(isCurrentlyLocked), lockText);

    if (layer->type() == LayerType::Image) {
        if (!document.pixelSelection().isNull()) {
            menu->addSeparator();
            const QString maskInsideText = i18n
                ? i18n->t("editor", "canvas.context.maskInside")
                : QStringLiteral("Mask: keep inside selection");
            const QString maskOutsideText = i18n
                ? i18n->t("editor", "canvas.context.maskOutside")
                : QStringLiteral("Mask: keep outside selection");
            const QString copySelectionText = i18n
                ? i18n->t("editor", "canvas.context.copySelection")
                : QStringLiteral("Copy selection to new layer");
            const QString cutSelectionText = i18n
                ? i18n->t("editor", "canvas.context.cutSelection")
                : QStringLiteral("Cut selection to new layer");
            const QString invertSelectionText = i18n
                ? i18n->t("editor", "canvas.context.invertSelection")
                : QStringLiteral("Invert selection");
            const QString cancelSelectionText = i18n
                ? i18n->t("editor", "canvas.context.cancelSelection")
                : QStringLiteral("Cancel selection");
            a.maskInsideAction = menu->addAction(ThemeIcons::actionMask(), maskInsideText);
            a.maskOutsideAction = menu->addAction(ThemeIcons::actionMask(), maskOutsideText);
            a.copySelectionAction = menu->addAction(ThemeIcons::actionCopy(), copySelectionText);
            a.cutSelectionAction = menu->addAction(ThemeIcons::actionCut(), cutSelectionText);
            menu->addSeparator();
            a.invertSelectionAction = menu->addAction(ThemeIcons::actionInvertSelection(), invertSelectionText);
            a.clearSelectionAction = menu->addAction(ThemeIcons::actionDeselect(), cancelSelectionText);
        }
        menu->addSeparator();
        const QString aiDialogText = i18n ? i18n->t("editor", "canvas.context.aiDialog")
                                          : QStringLiteral("Remove Background with AI...");
        const QString aiQuickText = i18n ? i18n->t("editor", "canvas.context.aiQuick")
                                         : QStringLiteral("Quick Background Removal (1-Click)");
        a.removeBgAiDialogAction = menu->addAction(ThemeIcons::actionSparklesAi(), aiDialogText);
        a.removeBgAiQuickAction = menu->addAction(ThemeIcons::actionMagicQuick(), aiQuickText);
        const QString selectSubjectText = i18n
            ? i18n->t("editor", "canvas.context.selectSubject")
            : QStringLiteral("Select Subject (AI)...");
        a.selectSubjectAiAction = menu->addAction(ThemeIcons::actionSparklesAi(), selectSubjectText);
    }

    return a;
}

std::unique_ptr<QMenu> buildMenu(QWidget* parent,
                                 Document& document,
                                 const LayerId& layerId,
                                 I18nService* i18n)
{
    Layer* layer = document.findLayer(layerId);
    if (!layer || layer->type() == LayerType::Background)
        return nullptr;

    auto menu = std::make_unique<QMenu>(parent);
    populateMenu(menu.get(), document, layer, i18n);
    return menu;
}

bool show(QWidget* parent,
          Document& document,
          CommandStack* history,
          I18nService* i18n,
          const LayerId& layerId,
          const QPoint& globalPos,
          CanvasView* canvas)
{
    Layer* layer = document.findLayer(layerId);
    if (!layer || layer->type() == LayerType::Background)
        return false;

    QMenu menu(parent);
    MenuActions a = populateMenu(&menu, document, layer, i18n);

    // Snapshots antes do exec() (loop de eventos aninhado: undo/async podem
    // apagar a camada enquanto o menu está aberto → ponteiro dangling).
    const LayerId id = layerId;
    const AffineTransform oldTransform = layer->transform;
    const bool wasLocked = layer->locked || layer->locks.all;

    QAction* chosen = menu.exec(globalPos);
    if (!chosen)
        return false;

    // Re-fetch depois do exec: se a camada foi apagada no meio, as ações que
    // precisam dela viram no-op.
    Layer* cur = document.findLayer(id);

    if (chosen == a.invertSelectionAction) {
        cc::executeSetPixelSelection(
            document, history,
            SelectionOperations::inverted(document.pixelSelection()),
            QStringLiteral("selection.invert"));
        if (canvas) canvas->update();
    } else if (chosen == a.clearSelectionAction) {
        cc::executeSetPixelSelection(
            document, history, QImage(), QStringLiteral("selection.clear"));
        if (canvas) canvas->update();
    } else if (chosen == a.copySelectionAction || chosen == a.cutSelectionAction) {
        if (!cur)
            return false;
        LayerId createdId;
        if (SelectionOperations::extractToLayer(
                document, history, id, chosen == a.cutSelectionAction, &createdId)) {
            if (chosen == a.cutSelectionAction && canvas) {
                canvas->setSelectedLayer(createdId);
            }
            if (canvas) canvas->update();
        }
    } else if (chosen == a.maskInsideAction || chosen == a.maskOutsideAction) {
        if (!cur)
            return false;
        if (SelectionOperations::createMaskFromSelection(
                document, history, id, chosen == a.maskInsideAction)) {
            if (canvas) canvas->update();
        }
    } else if (chosen == a.removeBgAiDialogAction) {
        if (canvas && cur) canvas->openAiBackgroundRemoval(id);
    } else if (chosen == a.removeBgAiQuickAction) {
        if (canvas && cur) canvas->removeBackgroundAiQuick(id);
    } else if (chosen == a.selectSubjectAiAction) {
        if (canvas && cur) canvas->selectSubjectWithAi(id);
    } else if (chosen == a.duplicateAction) {
        if (canvas) emit canvas->duplicateRequested(id);
    } else if (chosen == a.deleteAction) {
        if (canvas) emit canvas->deleteRequested(id);
    } else if (chosen == a.frontAction) {
        if (history) {
            history->execute(std::make_unique<ReorderLayerCommand>(
                document, id, document.parentOf(id), -1));
        } else {
            document.reorderLayer(id, document.parentOf(id), -1);
        }
    } else if (chosen == a.backAction) {
        if (history) {
            history->execute(std::make_unique<ReorderLayerCommand>(
                document, id, document.parentOf(id), 0));
        } else {
            document.reorderLayer(id, document.parentOf(id), 0);
        }
    } else if (chosen == a.flipHAction) {
        const auto locks = document.effectiveLocks(id);
        if (cur && !locks.all && !locks.position) {
            const AffineTransform oldT = oldTransform;
            AffineTransform newT = oldT;
            newT.scaleX = -newT.scaleX;
            document.setLayerTransform(id, newT);
            if (canvas) emit canvas->transformCommitted(id, oldT, newT);
        }
    } else if (chosen == a.flipVAction) {
        const auto locks = document.effectiveLocks(id);
        if (cur && !locks.all && !locks.position) {
            const AffineTransform oldT = oldTransform;
            AffineTransform newT = oldT;
            newT.scaleY = -newT.scaleY;
            document.setLayerTransform(id, newT);
            if (canvas) emit canvas->transformCommitted(id, oldT, newT);
        }
    } else if (chosen == a.centerAction) {
        const auto locks = document.effectiveLocks(id);
        if (cur && !locks.all && !locks.position) {
            const AffineTransform oldT = oldTransform;
            AffineTransform newT = oldT;
            newT.position = QPointF(document.width() / 2.0, document.height() / 2.0);
            document.setLayerTransform(id, newT);
            if (canvas) emit canvas->transformCommitted(id, oldT, newT);
        }
    } else if (chosen == a.lockAction) {
        const bool current = wasLocked;
        const bool newLock = !current;
        if (history) {
            history->execute(std::make_unique<LayerLockCommand>(
                document, id, QStringLiteral("layer.lock"),
                &Document::setLayerLocked, current, newLock));
        } else {
            document.setLayerLocked(id, newLock);
        }
    }

    return true;
}

} // namespace CanvasContextMenu
} // namespace cc
