#pragma once

#include <QStringList>

#include <vector>

#include "core/markdown_parser.h"

// Структура документа Markdown, как её понимает конвертер: какие строки
// образуют блок и что находится внутри контейнеров. Внутренний заголовок:
// он не входит в интерфейс библиотеки core.
namespace mdeditor::md {

// Как понимаются строки текстового блока.
enum class TextBlockKind {
    Definitions,     // Только определения ссылок.
    Paragraph,
    SetextHeading,   // Абзац, за которым следует подчёркивание.
    Table,
};

struct TextBlock {
    TextBlockKind kind = TextBlockKind::Paragraph;
    int end = 0;           // Индекс первой строки после блока.
    int headingLevel = 0;  // SetextHeading: уровень заголовка.
};

struct ListItem {
    // Содержимое элемента без отступа, который принадлежит элементу.
    QStringList lines;
    // Пустая строка отделяет элемент от предыдущего.
    bool blankLineBefore = false;
    // В элементе есть блоки, разделённые пустой строкой.
    bool blankLineInside = false;
    int blankLinesAfter = 0;
};

struct Block {
    enum class Kind {
        IndentedCode,
        Fence,
        Heading,
        ThematicBreak,
        Quote,
        List,
        Html,
        Text,
    };

    Kind kind = Kind::Text;
    // Индекс первой строки после блока.
    int end = 0;
    TextBlock text;             // Text
    QStringList quoteLines;     // Quote: содержимое без маркеров.
    std::vector<ListItem> items;  // List
};

// Блок, который начинается со строки from. Строка должна быть непустой и
// иметь отступ менее четырёх колонок.
Block nextBlock(const QStringList& lines, int from);

// Является ли последний блок строк абзацем, который не закрыт. Только такой
// абзац принимает ленивые строки продолжения: строки без маркера цитаты или
// без отступа элемента списка.
bool endsWithOpenParagraph(const QStringList& lines);

}  // namespace mdeditor::md
