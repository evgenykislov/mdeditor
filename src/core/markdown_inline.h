#pragma once

#include <QString>

#include <memory>
#include <vector>

#include "core/markdown_parser.h"

// Встроенный уровень конвертера Markdown: узлы, из которых состоит
// встроенное содержимое блока. Внутренний заголовок: он не входит в
// интерфейс библиотеки core.
namespace mdeditor::md {

struct InlineNode {
    enum class Type {
        Text,        // literal: символы текста. Разметки в них не остаётся.
        Code,        // literal: код.
        SoftBreak,   // Разрыв строки внутри абзаца.
        HardBreak,   // Разрыв строки, который также разрывает строку в выводе.
        RawHtml,     // literal: HTML, как он был написан.
        Emphasis,    // level: 1 — это <em>, 2 — это <strong>.
        Strikethrough,
        Link,        // destination и title. Дети — текст ссылки.
        Image,       // destination и title. Дети — альтернативный текст.
    };

    Type type = Type::Text;
    QString literal;
    int level = 0;
    QString destination;
    QString title;

    InlineNode* parent = nullptr;
    InlineNode* firstChild = nullptr;
    InlineNode* lastChild = nullptr;
    InlineNode* previous = nullptr;
    InlineNode* next = nullptr;
};

// Дерево встроенных узлов. Деревом владеют все его узлы, где бы в дереве
// они ни находились.
class InlineTree {
public:
    InlineTree();
    ~InlineTree();
    InlineTree(const InlineTree&) = delete;
    InlineTree& operator=(const InlineTree&) = delete;

    // Узел, к которому относится содержимое блока.
    InlineNode* root() { return &root_; }
    const InlineNode* root() const { return &root_; }

    InlineNode* create(InlineNode::Type type, const QString& literal = QString());
    static void appendChild(InlineNode* parent, InlineNode* node);
    static void insertAfter(InlineNode* position, InlineNode* node);
    // Отсоединяет узел от его родителя. Дерево продолжает им владеть.
    static void unlink(InlineNode* node);
    // Перемещает узлы, которые следуют в его списке от first до last (не
    // включительно), в дети контейнера. Все узлы, которые следуют за first,
    // перемещаются, когда last равен null.
    static void moveNodesBetween(InlineNode* first, InlineNode* last, InlineNode* container);

private:
    InlineNode root_;
    std::vector<std::unique_ptr<InlineNode>> nodes_;
};

// Сканеры и вспомогательные функции: markdown_inline_scan.cpp.
bool decodeEntity(const QString& text, int position, QString* decoded, int* end);
QString escapeHtml(const QString& text);
QString encodeUrl(const QString& url);
QString unescapeText(const QString& text);
// Длина имени HTML-тега, который начинается в позиции position, или 0.
int tagNameLength(const QString& text, int position);
// Длина конструкции сырого HTML, которая начинается с '<' в позиции position
// (тег, комментарий, инструкция обработки, объявление или секция CDATA),
// или 0, когда её нет.
int htmlLength(const QString& text, int position);
// Длина автоссылки, которая начинается с '<' в позиции position, или 0. К
// адресу добавляется префикс "mailto:", когда автоссылка — адрес
// электронной почты.
int autolinkLength(const QString& text, int position, bool* isEmail);
// Длина серии символов-разделителей, которая начинается в позиции position,
// и то, может ли серия открывать и закрывать выделение.
int delimiterRunLength(const QString& text, int position, bool* canOpen, bool* canClose);
// Адрес ссылки, который начинается в позиции position: в угловых скобках или
// последовательность символов без пробельных. Возвращает его длину, или -1,
// когда адреса нет.
int scanLinkDestination(const QString& text, int position, QString* destination);
// Длина заголовка ссылки, который начинается в позиции position: текст в
// двойных кавычках, одинарных кавычках или круглых скобках. Возвращает 0,
// когда заголовка нет.
int scanLinkTitle(const QString& text, int position);
// Длина метки ссылки "[label]", которая начинается в позиции position, или 0.
// Метка возвращается без скобок и без пробельных символов вокруг неё.
int scanLinkLabel(const QString& text, int position, QString* label);
// Ключ, по которому сравниваются метки ссылок: без пробельных символов
// вокруг них, с цепочками пробельных символов, сжатыми до одного пробела,
// и без учёта регистра.
QString normalizeLabel(const QString& label);

// Разбор: markdown_inline_parse.cpp и файлы рядом с ним.
void parseInlines(const QString& text, const InlineContext& context, InlineTree* tree);
// Дерево в виде HTML.
QString renderInlineHtml(const InlineTree& tree);
// Текст узла и всего, что внутри него, без всякой разметки.
QString renderInlinePlainText(const InlineNode* node);

}  // namespace mdeditor::md
