#pragma once

#include <QTextBrowser>
#include <QUrl>

#include "core/rich_text_document.h"

class QLabel;
class QResizeEvent;
class QWheelEvent;

namespace mdeditor {

// Панель, которая показывает текст Markdown в виде отрендеренного документа.
// Документ создаётся заново каждый раз, когда текст показывается.
class MarkdownPreview : public QTextBrowser {
    Q_OBJECT

public:
    explicit MarkdownPreview(QWidget* parent = nullptr);

    // Показывает текст Markdown. Относительные пути изображений ищутся
    // в sourceDirectory.
    void showMarkdown(const QString& markdown, const QString& sourceDirectory);
    void setStyle(const TextStyle& style);

    // Строка исходника (дробная), которая стоит посередине видимой части
    // панели. Когда соответствие ещё не построено, возвращает ноль.
    double sourceLineAtViewportMiddle() const;
    // Ставит строку исходника посередине видимой части панели. Пока
    // соответствие не построено, ничего не делает.
    void centerOnSourceLine(double line);

    // Делает текст предпросмотра крупнее или мельче шагами по одному пункту.
    void changeZoom(int steps);
    int zoom() const { return zoom_; }

protected:
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    // Создаёт документ из текста Markdown и показывает его.
    void render();
    // Подгоняет изображения, которые шире панели, под её ширину.
    void fitImages();
    // Открывает ссылку программой системы. Относительный адрес означает
    // файл рядом с файлом Markdown.
    void openLink(const QUrl& link);

    QString markdown_;
    QString sourceDirectory_;
    TextStyle style_;
    int zoom_ = 0;
    ImageCache images_;
    // Каким блокам документа какие строки исходника соответствуют.
    SourceLineMap lineMap_;
    // Что панель говорит, когда показывать нечего.
    QLabel* placeholder_;
};

}  // namespace mdeditor
