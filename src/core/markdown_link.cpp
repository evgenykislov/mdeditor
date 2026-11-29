#include "core/markdown_inline.h"

#include <QChar>

#include "core/markdown_inline_parser.h"
#include "core/markdown_structure.h"

namespace mdeditor::md {
namespace {

// Текст строк lines[from..to) как один текст: строки соединяются разрывами
// строки, а пробельные символы в начале строки не являются частью текста.
QString paragraphText(const QStringList& lines, int from, int to) {
    QString text;
    for (int index = from; index < to; ++index) {
        text += stripLeadingWhitespace(lines.at(index));
        text += QChar(u'\n');
    }
    return text;
}

int skipSpaces(const QString& text, int position) {
    while (position < text.size() &&
           (text.at(position) == u' ' || text.at(position) == u'\t')) {
        ++position;
    }
    return position;
}

// Пропускает пробельные символы и не более одного разрыва строки.
int skipSpacesAndLineBreak(const QString& text, int position) {
    position = skipSpaces(text, position);
    if (position < text.size() && text.at(position) == u'\n') {
        position = skipSpaces(text, position + 1);
    }
    return position;
}

// Следуют ли за позицией position только конец строки или конец текста.
bool isLineEnd(const QString& text, int position) {
    position = skipSpaces(text, position);
    return position == text.size() || text.at(position) == u'\n';
}

// Разбирает определение ссылки, которое начинается в позиции position:
// "[метка]: адрес \"заголовок\"". Метка и адрес с заголовком возвращаются
// без экранирования и символьных ссылок. Возвращает позицию после
// определения, то есть начало следующей строки, или position, когда
// определения там нет.
int parseReference(const QString& text, int position, QString* label,
                   LinkDefinition* definition) {
    int current = position;
    const int labelLength = scanLinkLabel(text, current, label);
    if (labelLength == 0 || label->isEmpty()) return position;
    current += labelLength;

    // Двоеточие после метки.
    if (current >= text.size() || text.at(current) != u':') return position;
    ++current;

    // Адрес: он может стоять на следующей строке.
    current = skipSpacesAndLineBreak(text, current);
    QString destination;
    const int destinationLength = scanLinkDestination(text, current, &destination);
    if (destinationLength < 0) return position;
    current += destinationLength;

    // Заголовок необязателен: он должен быть отделён от адреса пробельными
    // символами и может стоять на следующей строке.
    const int beforeTitle = current;
    current = skipSpacesAndLineBreak(text, current);
    int titleLength = 0;
    if (current != beforeTitle) {
        titleLength = scanLinkTitle(text, current);
        // То, что следует за адресом, не является заголовком: определения
        // у него нет.
        current = titleLength > 0 ? current + titleLength : beforeTitle;
    }
    if (!isLineEnd(text, current)) {
        // За заголовком следует что-то ещё. Определение всё же допустимо,
        // когда один адрес уходит вместе с концом строки.
        if (titleLength == 0) return position;
        current = beforeTitle;
        if (!isLineEnd(text, current)) return position;
        titleLength = 0;
    }

    definition->destination = cleanUrl(destination);
    definition->title = titleLength > 0 ? cleanTitle(text.mid(current - titleLength, titleLength))
                                        : QString();
    // Определение забирает остаток строки.
    current = skipSpaces(text, current);
    if (current < text.size() && text.at(current) == u'\n') ++current;
    return current;
}

}  // namespace

int leadingDefinitionLines(const QStringList& lines, int from, int to) {
    const QString text = paragraphText(lines, from, to);
    int position = 0;
    while (position < text.size() && text.at(position) == u'[') {
        QString label;
        LinkDefinition definition;
        const int next = parseReference(text, position, &label, &definition);
        if (next == position) break;
        position = next;
    }
    // Каждое определение заканчивается разрывом строки после него.
    return text.left(position).count(u'\n');
}

void addLeadingDefinitions(const QStringList& lines, int from, int to,
                           LinkDefinitions* definitions) {
    const QString text = paragraphText(lines, from, to);
    int position = 0;
    while (position < text.size() && text.at(position) == u'[') {
        QString label;
        LinkDefinition definition;
        const int next = parseReference(text, position, &label, &definition);
        if (next == position) break;
        // Первое определение метки — то, которое имеет значение.
        const QString key = normalizeLabel(label);
        if (!definitions->contains(key)) definitions->insert(key, definition);
        position = next;
    }
}

namespace {

// Определения собираются со всего документа, контейнеры включительно, но
// не из блоков, где текст не является Markdown: блоков кода.
void collectDefinitions(const QStringList& lines, LinkDefinitions* definitions) {
    int index = 0;
    while (index < lines.size()) {
        if (isBlank(lines.at(index))) {
            ++index;
            continue;
        }
        const Block block = nextBlock(lines, index);
        switch (block.kind) {
        case Block::Kind::Text:
            if (block.text.kind == TextBlockKind::Definitions) {
                addLeadingDefinitions(lines, index, block.end, definitions);
            }
            break;
        case Block::Kind::Quote:
            collectDefinitions(block.quoteLines, definitions);
            break;
        case Block::Kind::List:
            for (const ListItem& item : block.items) collectDefinitions(item.lines, definitions);
            break;
        default:
            break;
        }
        index = block.end;
    }
}

}  // namespace

LinkDefinitions collectLinkDefinitions(const QStringList& lines) {
    LinkDefinitions definitions;
    collectDefinitions(lines, &definitions);
    return definitions;
}

}  // namespace mdeditor::md
