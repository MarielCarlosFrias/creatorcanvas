#pragma once

#include <QDialog>

class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace cc {

class I18nService;

class DataMergeDialog final : public QDialog {
    Q_OBJECT

public:
    explicit DataMergeDialog(QWidget* parent = nullptr, I18nService* i18n = nullptr);

    QString mergedOutput() const;
    QString statusText() const;
    bool lastMergeOk() const { return m_lastMergeOk; }

public slots:
    void renderMerge();
    void clear();
    void loadCsv();

    void setTemplateText(const QString& text);
    void setCsvText(const QString& text);

private:
    QString trText(const char* key, const QString& fallback) const;

    I18nService* m_i18n = nullptr;
    QPlainTextEdit* m_template = nullptr;
    QPlainTextEdit* m_csv = nullptr;
    QPlainTextEdit* m_output = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_renderButton = nullptr;
    QPushButton* m_clearButton = nullptr;
    QPushButton* m_loadButton = nullptr;
    bool m_lastMergeOk = false;
};

} // namespace cc
