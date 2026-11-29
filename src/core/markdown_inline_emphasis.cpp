#include "core/markdown_inline_parser.h"

namespace mdeditor::md {
namespace {

// Колонка символа-разделителя в таблице самых низких открывателей.
int delimiterColumn(QChar character) {
    return character == u'*' ? 0 : character == u'_' ? 1 : 2;
}

}  // namespace

// Спаривает серии разделителей, которые заканчиваются внутри диапазона,
// начинающегося в stackBottom, следуя алгоритму CommonMark.
void InlineParser::processEmphasis(int stackBottom) {
    // Самый низкий разделитель, который всё ещё может открыть выделение для
    // закрывателя. Граница есть для каждого символа-разделителя, для
    // закрывателей, которые тоже могут открывать, и для тех, которые не
    // могут, и для каждой длины закрывателя по модулю три: когда у
    // закрывателя нет открывателя, разделители перед ним тоже не могут
    // открыть выделение для закрывателей того же вида.
    int openersBottom[3][2][3];
    for (auto& characters : openersBottom) {
        for (auto& canOpen : characters) {
            for (int& cell : canOpen) cell = stackBottom;
        }
    }

    // Первый разделитель диапазона — первый закрыватель для рассмотрения.
    Delimiter* closer = nullptr;
    for (Delimiter* candidate = lastDelimiter_;
         candidate != nullptr && candidate->position >= stackBottom;
         candidate = candidate->previous) {
        closer = candidate;
    }

    while (closer != nullptr) {
        if (!closer->canClose) {
            closer = closer->next;
            continue;
        }
        const int column = delimiterColumn(closer->character);
        const int row = closer->canOpen ? 1 : 0;
        const int cell = closer->length % 3;
        const int lowestOpener = openersBottom[column][row][cell];

        // Ближайшая серия, которая может открыть выделение для закрывателя.
        Delimiter* opener = closer->previous;
        bool isOpened = false;
        while (opener != nullptr && opener->position >= lowestOpener) {
            if (opener->canOpen && opener->character == closer->character) {
                // Когда одна из двух серий может и открывать, и закрывать,
                // длины серий не должны в сумме давать кратное трём, если
                // только длина закрывателя сама не кратна трём.
                const bool isOdd =
                    (closer->canOpen || opener->canClose) && closer->length % 3 != 0 &&
                    (opener->length + closer->length) % 3 == 0;
                if (!isOdd) {
                    isOpened = true;
                    break;
                }
            }
            opener = opener->previous;
        }

        Delimiter* next = nullptr;
        if (isOpened) {
            next = closer->character == u'~' ? insertStrikethrough(opener, closer)
                                             : insertEmphasis(opener, closer);
        } else {
            openersBottom[column][row][cell] = closer->position;
            next = closer->next;
            // Закрыватель, который не может открывать, больше ни на что не годится.
            if (!closer->canOpen) removeDelimiter(closer);
        }
        closer = next;
    }

    // Разделители диапазона больше не нужны.
    while (lastDelimiter_ != nullptr && lastDelimiter_->position >= stackBottom) {
        removeDelimiter(lastDelimiter_);
    }
}

// Создаёт выделение из одного или двух символов каждой из двух серий.
// Содержимым выделения является то, что стоит между сериями. Возвращает
// закрыватель, который рассматривается следующим: тот же самый, когда в нём
// остались символы.
Delimiter* InlineParser::insertEmphasis(Delimiter* opener, Delimiter* closer) {
    const int use =
        opener->node->literal.size() >= 2 && closer->node->literal.size() >= 2 ? 2 : 1;

    InlineNode* emphasis = tree_->create(InlineNode::Type::Emphasis);
    emphasis->level = use;
    // То, что стоит между сериями, становится содержимым выделения.
    InlineTree::moveNodesBetween(opener->node, closer->node, emphasis);
    InlineTree::insertAfter(opener->node, emphasis);

    // Оставшиеся символы остаются снаружи выделения: слева от него для
    // открывающей серии, справа — для закрывающей.
    opener->node->literal.chop(use);
    closer->node->literal = closer->node->literal.mid(use);

    // Серии между ними находятся внутри выделения.
    Delimiter* between = closer->previous;
    while (between != nullptr && between != opener) {
        Delimiter* previous = between->previous;
        removeDelimiter(between);
        between = previous;
    }
    if (opener->node->literal.isEmpty()) {
        InlineTree::unlink(opener->node);
        removeDelimiter(opener);
    }
    if (closer->node->literal.isEmpty()) {
        InlineTree::unlink(closer->node);
        Delimiter* next = closer->next;
        removeDelimiter(closer);
        return next;
    }
    return closer;
}

// Зачёркивание создаётся двумя сериями из двух тильд. Возвращает
// закрыватель, который рассматривается следующим.
Delimiter* InlineParser::insertStrikethrough(Delimiter* opener, Delimiter* closer) {
    // Обе серии содержат по две тильды, поэтому используются все они.
    InlineNode* strikethrough = opener->node;
    strikethrough->type = InlineNode::Type::Strikethrough;
    strikethrough->literal.clear();
    InlineTree::moveNodesBetween(strikethrough, closer->node, strikethrough);
    InlineTree::unlink(closer->node);

    Delimiter* next = closer->next;
    Delimiter* between = closer->previous;
    while (between != nullptr && between != opener) {
        Delimiter* previous = between->previous;
        removeDelimiter(between);
        between = previous;
    }
    removeDelimiter(closer);
    removeDelimiter(opener);
    return next;
}

}  // namespace mdeditor::md
