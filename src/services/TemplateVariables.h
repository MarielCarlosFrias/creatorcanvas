#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

namespace cc {

struct TemplateRenderResult {
    QString output;
    QStringList variables; // unique placeholder names, sorted
    QStringList missing;   // unique names without values, sorted
    QStringList errors;
    bool ok = true;
};

/// Render `{{name}}` placeholders. `{{ name }}` is accepted; names contain
/// ASCII letters/digits/_/.- and must start with a letter or `_`.
/// When `requireAll` is true, missing values make `ok == false`.
/// Invalid placeholder syntax always makes `ok == false`.
TemplateRenderResult renderTemplate(const QString& templ,
                                   const QMap<QString, QString>& values,
                                   bool requireAll = false);

QStringList templateVariables(const QString& templ);

} // namespace cc
