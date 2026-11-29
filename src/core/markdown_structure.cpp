#include "core/markdown_structure.h"

#include <QChar>

#include <utility>

namespace mdeditor::md {
namespace {

// Содержимое строки цитаты: без маркера и одной колонки пробельных
// символов после него.
QString quoteContent(const QString& line) {
    // Маркер заменяется пробелом и убирается вместе с одной колонкой
    // пробельных символов после него. Так позиции табуляции результата —
    // это позиции табуляции строки.
    const int indent = indentation(line);
    return stripColumns(QString(indent + 1, u' ') + line.mid(indent + 1), indent + 2);
}

// Подчёркивание заголовка Setext не может лениво продолжать абзац: это текст
// абзаца. Символы экранированы, чтобы строка оставалась текстом и для
// рендерера.
QString asTextLine(const QString& line) {
    const int indent = indentation(line);
    QString text = line.left(indent);
    for (const QChar c : stripTrailing(line.mid(indent))) {
        text += QChar(u'\\');
        text += c;
    }
    return text;
}

// Содержимое цитаты, которая начинается со строки from. Строки, которые
// лениво продолжают абзац цитаты, без маркера, являются её частью.
QStringList collectQuote(const QStringList& lines, int from, int* end) {
    QStringList inner;
    // Известно ли, что собранные к этому моменту строки заканчиваются
    // абзацем, который не закрыт. Выяснять это затратно, поэтому это
    // делается, только когда ленивая строка продолжения делает это
    // необходимым.
    bool paragraphIsOpen = false;
    int index = from;
    while (index < lines.size()) {
        const QString& line = lines.at(index);
        if (isQuoteLine(line)) {
            const QString content = quoteContent(line);
            // Пустая строка или новый блок закрывают абзац.
            if (isBlank(content) || interruptsParagraph(content)) paragraphIsOpen = false;
            inner << content;
            ++index;
            continue;
        }
        // Пустая строка заканчивает цитату: цитаты, разделённые пустыми
        // строками, различны. Пустая строка самой цитаты имеет маркер.
        if (isBlank(line)) break;
        // Строки ниже не имеют ни маркера, ни отступа блока кода: они могут
        // только продолжать абзац.
        if (!paragraphIsOpen && !endsWithOpenParagraph(inner)) break;
        // Строка, которая начинает блок, начинает его вне цитаты.
        // Подчёркивание заголовка Setext не является началом блока: это
        // текст. Та же строка дефисов может быть тематическим разрывом, и
        // тогда она им является.
        const bool isUnderline = !isThematicBreak(line) && isSetextUnderline(line);
        if (!isUnderline && startsBlock(line)) break;
        inner << (isUnderline ? asTextLine(line) : line);
        paragraphIsOpen = true;
        ++index;
    }
    *end = index;
    return inner;
}

// Есть ли у строк пустая строка между их блоками. Пустые строки внутри
// блока, например блока кода в ограждении или вложенного списка, являются
// частью этого блока и не считаются.
bool hasBlankLineBetweenBlocks(QStringList lines) {
    // Пустая первая строка элемента списка не находится между двумя блоками.
    while (!lines.isEmpty() && isBlank(lines.first())) lines.removeFirst();
    int index = 0;
    while (index < lines.size()) {
        if (isBlank(lines.at(index))) return true;
        index = nextBlock(lines, index).end;
    }
    return false;
}

// Строки элемента списка, который начинается со строки from. Возвращает
// индекс первой строки, которая не принадлежит элементу.
int collectListItem(const QStringList& lines, int from, const ListMarker& marker,
                    ListItem* item) {
    // Сам маркер не является частью содержимого. Отступ элемента
    // отсчитывается от начала строки: маркер заменяется пробелами, чтобы
    // позиции табуляции строки не сдвигались.
    item->lines << stripColumns(QString(marker.end, u' ') + lines.at(from).mid(marker.end),
                                marker.contentIndent);
    // Элемент списка может начинаться не более чем с одной пустой строки:
    // когда его первая строка пуста, следующая пустая строка уже заканчивает
    // его.
    const bool beginsBlank = isBlank(item->lines.first());
    bool hasContent = !beginsBlank;
    bool paragraphIsOpen = false;
    int blankLines = 0;
    int next = from + 1;
    while (next < lines.size()) {
        const QString& line = lines.at(next);
        if (isBlank(line)) {
            if (!hasContent) break;
            ++blankLines;
            ++next;
            continue;
        }
        if (indentation(line) >= marker.contentIndent) {
            // Сдвинутая строка является частью элемента. Пустые строки перед
            // ней тоже являются его частью.
            for (int blank = 0; blank < blankLines; ++blank) item->lines << QString();
            item->lines << stripColumns(line, marker.contentIndent);
            blankLines = 0;
            hasContent = true;
            paragraphIsOpen = false;
            ++next;
            continue;
        }
        const QString content = line.mid(indentation(line));
        // Тематический разрыв заканчивает список, и любой маркер списка
        // начинает другой элемент или другой список.
        if (isThematicBreak(content) || matchListMarker(line)) break;
        // Абзац не может продолжаться после пустой строки.
        if (blankLines > 0) break;
        // Строки ниже имеют недостаточный отступ: они могут только
        // продолжать абзац элемента.
        if (!paragraphIsOpen && !endsWithOpenParagraph(item->lines)) break;
        // Строка, которая начинает блок, начинает его вне элемента.
        // Подчёркивание заголовка Setext не является началом блока: это
        // текст.
        const bool isUnderline = isSetextUnderline(line);
        if (!isUnderline && startsBlock(line)) break;
        item->lines << (isUnderline ? asTextLine(line) : line);
        paragraphIsOpen = true;
        ++next;
    }
    item->blankLinesAfter = blankLines;
    item->blankLineInside = hasBlankLineBetweenBlocks(item->lines);
    return next;
}

// Элементы списка, который начинается со строки from. Список заканчивается
// на строке, которая не является маркером того же вида, или на тематическом
// разрыве.
std::vector<ListItem> collectList(const QStringList& lines, int from, int* end) {
    const ListMarker first = *matchListMarker(lines.at(from));
    std::vector<ListItem> items;
    int blankLines = 0;
    int index = from;
    while (index < lines.size()) {
        const QString& line = lines.at(index);
        if (isBlank(line)) {
            ++blankLines;
            ++index;
            continue;
        }
        const auto marker = matchListMarker(line);
        if (!marker || !isSameList(first, *marker) ||
            isThematicBreak(line.mid(indentation(line)))) {
            break;
        }
        ListItem item;
        item.blankLineBefore = blankLines > 0 && !items.empty();
        index = collectListItem(lines, index, *marker, &item);
        blankLines = item.blankLinesAfter;
        items.push_back(std::move(item));
    }
    // Пустые строки после последнего элемента не являются частью списка.
    *end = index - blankLines;
    return items;
}

// Текстовый блок, который начинается со строки from: определения ссылок,
// абзац, заголовок Setext или таблица.
TextBlock scanTextBlock(const QStringList& lines, int from) {
    const int count = lines.size();
    // Определения ссылок дают цели ссылкам по меткам. Они убираются из
    // документа: когда текст начинается с них, блок состоит из них.
    // Определение не может покинуть абзац: оно заканчивается там, где
    // находится первая пустая строка.
    int paragraphEnd = from;
    while (paragraphEnd < count && !isBlank(lines.at(paragraphEnd))) ++paragraphEnd;
    const int definitions = leadingDefinitionLines(lines, from, paragraphEnd);
    if (definitions > 0) return {TextBlockKind::Definitions, from + definitions, 0};

    int index = from;

    TextBlock block;
    int textLines = 0;
    while (index < count) {
        const QString& line = lines.at(index);
        if (isBlank(line)) break;
        // Строка заголовков, за которой следует строка-разделитель, делает
        // таблицу. Таблица имеет преимущество перед заголовком Setext.
        if (textLines == 1 && lines.at(from).contains(u'|')) {
            const QStringList header = splitTableRow(lines.at(from));
            if (matchTableDelimiterRow(line, header.size())) {
                ++index;
                while (index < count && !isBlank(lines.at(index)) &&
                       !interruptsParagraph(lines.at(index))) {
                    ++index;
                }
                block.kind = TextBlockKind::Table;
                break;
            }
        }
        if (textLines > 0) {
            if (isSetextUnderline(line)) {
                block.kind = TextBlockKind::SetextHeading;
                block.headingLevel = setextLevel(stripTrailing(line.mid(indentation(line))));
                ++index;
                break;
            }
            if (interruptsParagraph(line)) break;
        }
        ++textLines;
        ++index;
    }
    block.end = index;
    return block;
}

}  // namespace

Block nextBlock(const QStringList& lines, int from) {
    const int count = lines.size();
    const QString& line = lines.at(from);
    Block block;

    // Блок кода с отступом: четыре колонки отступа или больше.
    if (indentation(line) >= kTabWidth) {
        block.kind = Block::Kind::IndentedCode;
        block.end = indentedCodeEnd(lines, from, count);
        return block;
    }

    const QString content = line.mid(indentation(line));
    if (matchFence(line)) {
        block.kind = Block::Kind::Fence;
        const Fence fence = *matchFence(line);
        int end = from + 1;
        while (end < count && !isClosingFence(lines.at(end), fence)) ++end;
        // Ограждение без закрытия идёт до конца документа.
        block.end = end < count ? end + 1 : count;
        return block;
    }
    if (matchHeading(content)) {
        block.kind = Block::Kind::Heading;
        block.end = from + 1;
        return block;
    }
    if (isThematicBreak(content)) {
        block.kind = Block::Kind::ThematicBreak;
        block.end = from + 1;
        return block;
    }
    if (isQuoteLine(line)) {
        block.kind = Block::Kind::Quote;
        block.quoteLines = collectQuote(lines, from, &block.end);
        return block;
    }
    if (matchListMarker(line)) {
        block.kind = Block::Kind::List;
        block.items = collectList(lines, from, &block.end);
        return block;
    }
    if (const HtmlBlockStart html = matchHtmlBlock(content);
        html.kind != HtmlBlock::None) {
        block.kind = Block::Kind::Html;
        block.end = htmlBlockEnd(lines, from, count, html);
        return block;
    }
    block.kind = Block::Kind::Text;
    block.text = scanTextBlock(lines, from);
    block.end = block.text.end;
    return block;
}

bool endsWithOpenParagraph(const QStringList& lines) {
    bool isOpen = false;
    int index = 0;
    while (index < lines.size()) {
        if (isBlank(lines.at(index))) {
            isOpen = false;
            ++index;
            continue;
        }
        const Block block = nextBlock(lines, index);
        switch (block.kind) {
        case Block::Kind::Quote:
            isOpen = endsWithOpenParagraph(block.quoteLines);
            break;
        case Block::Kind::List:
            isOpen = !block.items.empty() && endsWithOpenParagraph(block.items.back().lines);
            break;
        case Block::Kind::Text:
            isOpen = block.text.kind == TextBlockKind::Paragraph;
            break;
        default:
            isOpen = false;
            break;
        }
        index = block.end;
    }
    return isOpen;
}

}  // namespace mdeditor::md
