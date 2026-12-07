#pragma once

#include <QString>

#include <vector>

namespace mdeditor {

// Куда идёт HTML: в файл для веб-браузеров или в движок форматированного
// текста Qt, который рисует предпросмотр и делает экспорт в PDF.
enum class RenderTarget { WebPage, RichText };

struct MarkdownRenderOptions {
    RenderTarget target = RenderTarget::WebPage;
};

// Преобразует Markdown в семантический фрагмент HTML: всё, что идёт между
// <body> и </body>, без окружающего документа.
//
// Когда blockStartLines не равен nullptr, в начало текста каждого блока
// добавляется метка kBlockMark, а в список записывается первая строка
// исходника этого блока: k-я метка в HTML соответствует k-й записи списка.
// По этой паре документ предпросмотра строит карту соответствия своих
// блоков строкам исходника.
QString markdownToHtml(const QString& markdown,
                       const MarkdownRenderOptions& options = {},
                       std::vector<int>* blockStartLines = nullptr);

// Метка начала блока: два невидимых символа нулевой ширины U+200B подряд.
// Такие два символа пользователь в текст не вводит, поэтому документ
// предпросмотра отличает метки от собственного текста надёжно.
inline const QString kBlockMark = QStringLiteral("\u200B\u200B");

// Заголовок документа: текст его заголовка первого уровня. Запасной вариант
// возвращается, когда такого заголовка в документе нет.
QString documentTitle(const QString& markdown, const QString& fallback);

}  // namespace mdeditor
