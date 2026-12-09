#pragma once

#include "LayerComps.h"
#include "WebSlice.h"
#include "../layers/Layer.h"

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QUuid>
#include <memory>
#include <vector>

namespace cc {

/// Immutable project snapshot metadata plus its serialized payload.
struct DocumentVersion
{
    QUuid id;
    QString name;
    QString description;
    QDateTime createdAt;
    quint64 revision = 0;
    QByteArray snapshot;
    std::shared_ptr<GroupLayer> rootSnapshot;
    std::vector<LayerComp> layerComps;
    std::vector<WebSlice> webSlices;
};

} // namespace cc
