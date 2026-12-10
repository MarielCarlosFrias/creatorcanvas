#pragma once

#include <QImage>
#include <QRect>
#include <QString>

#include "core/Document.h"

namespace cc {

class CommandStack;

/// Single entry point for non-destructive operations on the active pixel
/// selection. UI widgets and tools must not compose layer masks themselves.
class SelectionOperations final
{
public:
    static QImage inverted(const QImage& selection);

    /// Converte a seleção ativa para o bitmap local de uma camada. Uma
    /// seleção Layer já é local e só é aceite com as dimensões exatas; uma
    /// seleção Document é amostrada através da transformação completa da
    /// camada (incluindo os grupos ancestrais, na ordem usada pelo renderer).
    static QImage selectionMaskInLayerSpace(const Document& document,
                                            const ImageLayer& image,
                                            const QImage& selection,
                                            SelectionSpace space);

    /// Inverso de `selectionMaskInLayerSpace` para origem Layer: converte uma
    /// máscara no espaço local da camada para uma máscara Document-space do
    /// tamanho do canvas, aplicando a transformação completa da camada
    /// (incluindo grupos ancestrais, na ordem usada pelo renderer).
    /// `space==Document` verifica apenas o tamanho e devolve uma cópia.
    /// Devolve vazio quando a conversão não é possível.
    static QImage maskInDocumentSpace(const Document& document,
                                     const ImageLayer& image,
                                     const QImage& selection,
                                     SelectionSpace space);

    static bool extract(const QImage& source, const QImage& selection,
                        QImage* image, QRect* bounds);
    static bool extractToLayer(Document& document, CommandStack* history,
                               const LayerId& sourceId, bool cut,
                               LayerId* createdId = nullptr);
    static bool createMaskFromSelection(Document& document, CommandStack* history,
                                        const LayerId& layerId, bool keepInside);

    /// Compatibility alias (historical name; misleading - this CREATES a mask
    /// from the current selection rather than applying an existing mask).
    static bool applyMask(Document& document, CommandStack* history,
                          const LayerId& layerId, bool keepInside)
    {
        return createMaskFromSelection(document, history, layerId, keepInside);
    }

    /// Photocraft/Photoshop core behavior: can this layer's pixels be
    /// edited right now? Checks effective locks (union with ancestors)
    /// AND the legacy `locked` flag. Returns false with a reason when
    /// blocked — every mutation path (filters, adjustments, tools, AI)
    /// must call this BEFORE touching pixels.
    static bool canEditPixels(const Document& doc, const LayerId& id,
                              QString* whyNot = nullptr);

    /// Photocraft/Photoshop core behavior: composite the modified image
    /// with the original using the active selection as a mask.
    /// Where selection=255 use modified, where selection=0 keep original,
    /// in between lerp. Null or size-mismatched selection = modified as-is
    /// (no active selection = the edit applies to everything, as in PS
    /// when there is no selection). This is what makes "make a selection
    /// then apply a filter" only affect the selected area.
    static QImage applySelectionMask(const QImage& original,
                                     const QImage& modified,
                                     const QImage& selection);
};

} // namespace cc
