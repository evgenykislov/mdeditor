#pragma once

#include <QString>

namespace mdeditor {

// Автономная HTML-страница с отрендеренным Markdown внутри. Страница несёт
// свою собственную таблицу стилей и не зависит ни от какого другого файла.
QString wrapHtmlPage(const QString& bodyHtml, const QString& title);

// Таблица стилей страницы для веб-браузеров.
QString webStyleSheet();

// Таблица стилей для движка форматированного текста Qt, который рисует
// предпросмотр и делает экспорт в PDF. Движок понимает лишь часть CSS,
// поэтому страница получает таблицу стилей своей собственной.
// codeFontFamily — шрифт кода.
QString richTextStyleSheet(const QString& codeFontFamily);

}  // namespace mdeditor
