#pragma once

#include <QChar>
#include <QString>

#include <memory>
#include <vector>

#include "core/markdown_inline.h"

// Разбор встроенного содержимого блока. Внутренний заголовок: он не входит
// в интерфейс библиотеки core.
namespace mdeditor::md {

// Пробельные символы, как их знают сканеры ссылок и HTML-тегов: пробел,
// табуляция, разрыв строки или разрыв страницы.
bool isSpace(QChar character);
bool isAsciiAlphanumeric(QChar character);
bool isAsciiLetter(QChar character);
// Символ, из которого может состоять хост голого адреса: ASCII, и ни
// пробельный символ, ни знак препинания.
bool isHostCharacter(QChar character);
QString rtrimmed(QString text);

// Серия символов-разделителей, которая может открывать или закрывать выделение.
struct Delimiter {
    InlineNode* node = nullptr;
    QChar character;
    // Длина серии, как она была найдена. Она не меняется: правила спаривания
    // зависят от неё, а не от оставшейся части.
    int length = 0;
    bool canOpen = false;
    bool canClose = false;
    // Где серия заканчивается в тексте. Серии внутри текста ссылки
    // спариваются отдельно от серий снаружи неё.
    int position = 0;
    Delimiter* previous = nullptr;
    Delimiter* next = nullptr;
};

// Открывающая скобка ссылки или изображения.
struct Bracket {
    InlineNode* node = nullptr;
    bool image = false;
    // Внутри текста этой ссылки следует другая открывающая скобка.
    bool bracketAfter = false;
    // Где начинается текст ссылки.
    int position = 0;
};

class InlineParser {
public:
    InlineParser(const QString& text, const LinkDefinitions* links, InlineTree* tree)
        : text_(text), links_(links), tree_(tree), root_(tree->root()) {}

    void parse();

private:
    QChar peek() const { return position_ < text_.size() ? text_.at(position_) : QChar(); }

    // Добавляет узел с содержимым блока.
    InlineNode* append(InlineNode::Type type, const QString& literal = QString()) {
        InlineNode* node = tree_->create(type, literal);
        InlineTree::appendChild(root_, node);
        return node;
    }

    // Добавляет ссылку в содержимое блока. Её текст — это узел после неё.
    InlineNode* appendLink(const QString& destination, InlineNode::Type type = InlineNode::Type::Link);

    void parseOne();
    void handleNewline();
    void handleBackticks();
    void handleBackslash();
    void handleEntity();
    void handlePointyBrace();
    void handleDelimiter(QChar character);

    // Обрабатывает ']' ссылки или изображения: markdown_inline_links.cpp.
    void handleCloseBracket();
    // Автоссылки без угловых скобок (расширение GitHub Flavored Markdown).
    bool matchWwwAutolink();
    bool matchUrlAutolink();
    void linkEmailAddresses();
    void linkEmailAddressesIn(InlineNode* parent);
    void linkEmailAddressInText(InlineNode*& node);
    // Длина допустимого домена, который начинается в позиции start, или 0.
    int domainLength(int start, bool allowShort) const;
    // Конец голого адреса: знак препинания в его конце не является его частью.
    int addressEnd(int start, int end) const;

    // Спаривает серии разделителей: markdown_inline_emphasis.cpp.
    void processEmphasis(int stackBottom);
    Delimiter* insertEmphasis(Delimiter* opener, Delimiter* closer);
    Delimiter* insertStrikethrough(Delimiter* opener, Delimiter* closer);
    Delimiter* pushDelimiter(InlineNode* node, QChar character, int length, bool canOpen,
                             bool canClose);
    void removeDelimiter(Delimiter* delimiter);

    const QString& text_;
    const LinkDefinitions* links_;
    InlineTree* tree_;
    InlineNode* root_;
    int position_ = 0;
    // Разделителями владеет разборщик. Разделитель, убранный из списка,
    // остаётся выделенным, пока разборщик существует.
    std::vector<std::unique_ptr<Delimiter>> delimiters_;
    Delimiter* lastDelimiter_ = nullptr;
    std::vector<Bracket> brackets_;
    // Ссылка была создана, поэтому другая ссылка не может быть создана, пока
    // не откроется новая скобка.
    bool noLinkOpeners_ = false;
};

}  // namespace mdeditor::md
