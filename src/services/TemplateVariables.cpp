#include "TemplateVariables.h"

#include <QRegularExpression>
#include <QSet>

namespace cc {
namespace {

const QRegularExpression& namePattern()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^[A-Za-z_][A-Za-z0-9_.-]*$)"));
    return pattern;
}

QStringList sortedUnique(QSet<QString> values)
{
    QStringList list = values.values();
    list.sort(Qt::CaseSensitive);
    return list;
}

} // namespace

TemplateRenderResult renderTemplate(const QString& templ,
                                   const QMap<QString, QString>& values,
                                   bool requireAll)
{
    TemplateRenderResult result;
    QSet<QString> seen;
    QSet<QString> missing;
    int outputReserve = templ.size();
    result.output.reserve(outputReserve);

    int pos = 0;
    while (pos < templ.size()) {
        const int start = templ.indexOf(QStringLiteral("{{"), pos);
        if (start < 0) {
            result.output += templ.mid(pos);
            break;
        }

        result.output += templ.mid(pos, start - pos);
        const int nameStart = start + 2;
        const int end = templ.indexOf(QStringLiteral("}}"), nameStart);
        if (end < 0) {
            result.errors << QStringLiteral("Unclosed placeholder at character %1.").arg(start);
            result.ok = false;
            // Preserve no partial replacement for an invalid document.
            result.output = templ;
            result.variables = sortedUnique(seen);
            result.missing = sortedUnique(missing);
            return result;
        }

        const QString rawName = templ.mid(nameStart, end - nameStart);
        const QString name = rawName.trimmed();
        if (name.isEmpty() || !namePattern().match(name).hasMatch()) {
            result.errors << QStringLiteral("Invalid placeholder name at character %1.").arg(start);
            result.ok = false;
            result.output = templ;
            result.variables = sortedUnique(seen);
            result.missing = sortedUnique(missing);
            return result;
        }

        // A nested `{{` means the outer `{{` was not a valid placeholder.
        const int nested = templ.indexOf(QStringLiteral("{{"), nameStart);
        if (nested >= 0 && nested < end) {
            result.errors << QStringLiteral("Nested placeholder at character %1.").arg(start);
            result.ok = false;
            result.output = templ;
            result.variables = sortedUnique(seen);
            result.missing = sortedUnique(missing);
            return result;
        }

        seen.insert(name);
        if (values.contains(name)) {
            result.output += values.value(name);
        } else {
            missing.insert(name);
            // Non-strict rendering preserves the original token for later use.
            result.output += templ.mid(start, end + 2 - start);
        }
        pos = end + 2;
    }

    if (pos == 0 && templ.isEmpty())
        result.output.clear();

    result.variables = sortedUnique(seen);
    result.missing = sortedUnique(missing);
    if (requireAll && !result.missing.isEmpty()) {
        result.ok = false;
        for (const QString& name : result.missing)
            result.errors << QStringLiteral("Missing value for placeholder '%1'.").arg(name);
    }
    return result;
}

QStringList templateVariables(const QString& templ)
{
    const TemplateRenderResult result = renderTemplate(templ, {}, false);
    // Invalid syntax must not hide names discovered earlier; `renderTemplate`
    // returns its best-effort discovered set even when `ok` is false.
    return result.variables;
}

} // namespace cc
