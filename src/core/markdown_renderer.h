#pragma once

#include <QString>

namespace mdeditor {

// Куда идёт HTML: в файл для веб-браузеров или в движок форматированного
// текста Qt, который рисует предпросмотр и делает экспорт в PDF.
enum class RenderTarget { WebPage, RichText };

struct MarkdownRenderOptions {
    RenderTarget target = RenderTarget::WebPage;
};

// Преобразует Markdown в семантический фрагмент HTML: всё, что идёт между
// <body> и </body>, без окружающего документа.
QString markdownToHtml(const QString& markdown,
                       const MarkdownRenderOptions& options = {});

// Заголовок документа: текст его заголовка первого уровня. Запасной вариант
// возвращается, когда такого заголовка в документе нет.
QString documentTitle(const QString& markdown, const QString& fallback);

}  // namespace mdeditor
