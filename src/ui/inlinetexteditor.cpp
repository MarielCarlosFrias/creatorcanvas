#include "ui/inlinetexteditor.h"

#include <QPlainTextEdit>
#include <QKeyEvent>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>
#include <QWidget>
#include <algorithm>

namespace cc {

InlineTextEditor::InlineTextEditor(QWidget* parentCanvas)
    : QObject(parentCanvas)
    , m_parentCanvas(parentCanvas)
{
}

InlineTextEditor::~InlineTextEditor() = default;

void InlineTextEditor::ensureEditor()
{
    if (!m_textEditor && m_parentCanvas) {
        m_textEditor = new QPlainTextEdit(m_parentCanvas);
        m_textEditor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_textEditor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_textEditor->installEventFilter(this);
    }
}

void InlineTextEditor::startEdit(const LayerId& id, const TextLayer& layer, const QRectF& screenRect, double zoom)
{
    ensureEditor();
    if (!m_textEditor)
        return;

    m_editingTextId = id;
    m_originalContent = layer.content;

    // WYSIWYG: estiliza o editor com os próprios atributos do texto
    const QString hex = layer.color.name(QColor::HexRgb);
    const double px = std::max(6.0, layer.sizePt * (96.0 / 72.0) * zoom);

    // Texto claro sobre fundo claro fica ilegível: escurece o editor quando a cor do texto for clara
    const QColor textColor = layer.color;
    const double luminance = 0.299 * textColor.red()
                           + 0.587 * textColor.green()
                           + 0.114 * textColor.blue();
    const QString editorBg = luminance > 150 ? QStringLiteral("#26272b")
                                             : QStringLiteral("white");

    m_textEditor->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { background: %7; color: %1;"
        " border: 1px solid #2f6fed; padding: 0px;"
        " font-family: \"%2\"; font-size: %3px;"
        " font-weight: %4; font-style: %5; text-decoration: %6; }"
        "QPlainTextEdit { selection-background-color: #2f6fed;"
        " selection-color: %1; }")
        .arg(hex)
        .arg(layer.fontFamily)
        .arg(QString::number(px, 'f', 0))
        .arg(layer.bold ? QStringLiteral("bold") : QStringLiteral("normal"))
        .arg(layer.italic ? QStringLiteral("italic") : QStringLiteral("normal"))
        .arg(layer.underline ? QStringLiteral("underline") : QStringLiteral("none"))
        .arg(editorBg));

    const Qt::Alignment align =
        layer.align == TextAlignment::Center
            ? Qt::AlignCenter
            : (layer.align == TextAlignment::Right ? Qt::AlignRight : Qt::AlignLeft);

    m_textEditor->setGeometry(screenRect.toRect().adjusted(-2, -2, 2, 2));
    m_textEditor->setPlainText(layer.content);
    QTextOption option = m_textEditor->document()->defaultTextOption();
    option.setAlignment(align);
    m_textEditor->document()->setDefaultTextOption(option);
    QTextCursor cursor = m_textEditor->textCursor();
    cursor.select(QTextCursor::Document);
    QTextBlockFormat fmt;
    fmt.setAlignment(align);
    cursor.mergeBlockFormat(fmt);

    m_textEditor->show();
    m_textEditor->raise();
    m_textEditor->setFocus();
    m_textEditor->selectAll();
}

void InlineTextEditor::commit()
{
    if (!m_textEditor || m_editingTextId.isNull())
        return;

    const QString newContent = m_textEditor->toPlainText();
    const QString oldContent = m_originalContent;
    const LayerId id = m_editingTextId;

    m_editingTextId = LayerId();
    m_originalContent.clear();
    m_textEditor->hide();

    if (newContent != oldContent) {
        emit textCommitted(id, oldContent, newContent);
    }
}

void InlineTextEditor::cancel()
{
    m_editingTextId = LayerId();
    m_originalContent.clear();
    if (m_textEditor) {
        m_textEditor->hide();
    }
    emit editCancelled();
}

bool InlineTextEditor::isEditing() const
{
    return !m_editingTextId.isNull() && m_textEditor != nullptr && !m_textEditor->isHidden();
}

bool InlineTextEditor::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_textEditor) {
        if (event->type() == QEvent::KeyPress) {
            auto* keyEvent = static_cast<QKeyEvent*>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                cancel();
                return true;
            }
            if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)
                && (keyEvent->modifiers() & Qt::ControlModifier)) {
                commit();
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            if (isEditing()) {
                commit();
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace cc
