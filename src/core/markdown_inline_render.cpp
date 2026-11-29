#include "core/markdown_inline.h"

#include <QChar>

#include "core/markdown_inline_parser.h"

namespace mdeditor::md {
namespace {

QString quote(const QString& text) {
    return QStringLiteral("\"") + text + QStringLiteral("\"");
}

// href="…" с необязательным title="…". Адрес закодирован процентами.
QString linkAttributes(const InlineNode* node) {
    QString attributes =
        QStringLiteral(" href=") + quote(escapeHtml(encodeUrl(node->destination)));
    if (!node->title.isEmpty()) attributes += QStringLiteral(" title=") + quote(escapeHtml(node->title));
    return attributes;
}

void renderHtml(const InlineNode* parent, QString* out) {
    for (const InlineNode* node = parent->firstChild; node != nullptr; node = node->next) {
        switch (node->type) {
        case InlineNode::Type::Text:
            *out += escapeHtml(node->literal);
            break;
        case InlineNode::Type::Code:
            *out += QStringLiteral("<code>") + escapeHtml(node->literal) +
                    QStringLiteral("</code>");
            break;
        case InlineNode::Type::SoftBreak:
            *out += QChar(u'\n');
            break;
        case InlineNode::Type::HardBreak:
            *out += QStringLiteral("<br>\n");
            break;
        case InlineNode::Type::RawHtml:
            // Сырой HTML проходит через вывод без изменений.
            *out += node->literal;
            break;
        case InlineNode::Type::Emphasis: {
            const QString tag = node->level == 1 ? QStringLiteral("em") : QStringLiteral("strong");
            *out += QStringLiteral("<") + tag + QStringLiteral(">");
            renderHtml(node, out);
            *out += QStringLiteral("</") + tag + QStringLiteral(">");
            break;
        }
        case InlineNode::Type::Strikethrough:
            *out += QStringLiteral("<del>");
            renderHtml(node, out);
            *out += QStringLiteral("</del>");
            break;
        case InlineNode::Type::Link:
            *out += QStringLiteral("<a") + linkAttributes(node) + QStringLiteral(">");
            renderHtml(node, out);
            *out += QStringLiteral("</a>");
            break;
        case InlineNode::Type::Image:
            // Альтернативный текст — то, что говорит содержимое изображения,
            // когда оно читается как простой текст.
            *out += QStringLiteral("<img src=") + quote(escapeHtml(encodeUrl(node->destination))) +
                    QStringLiteral(" alt=") + quote(escapeHtml(renderInlinePlainText(node))) +
                    (node->title.isEmpty() ? QString()
                                          : QStringLiteral(" title=") + quote(escapeHtml(node->title))) +
                    QChar(u'>');
            break;
        }
    }
}

// Текст без всякой разметки: он используется для альтернативного текста
// изображений и для заголовков блоков.
void renderPlainText(const InlineNode* parent, QString* out) {
    for (const InlineNode* node = parent->firstChild; node != nullptr; node = node->next) {
        switch (node->type) {
        case InlineNode::Type::Text:
        case InlineNode::Type::Code:
        case InlineNode::Type::RawHtml:
            *out += node->literal;
            break;
        case InlineNode::Type::SoftBreak:
        case InlineNode::Type::HardBreak:
            *out += QChar(u'\n');
            break;
        default:
            renderPlainText(node, out);
            break;
        }
    }
}

}  // namespace

void parseInlines(const QString& text, const InlineContext& context, InlineTree* tree) {
    InlineParser parser(text, context.links, tree);
    parser.parse();
}

QString renderInlineHtml(const InlineTree& tree) {
    QString html;
    renderHtml(tree.root(), &html);
    return html;
}

QString renderInlinePlainText(const InlineNode* node) {
    QString text;
    renderPlainText(node, &text);
    return text;
}

QString renderInline(const QString& text, const InlineContext& context) {
    InlineTree tree;
    parseInlines(text, context, &tree);
    return context.plainText ? renderInlinePlainText(tree.root()) : renderInlineHtml(tree);
}

}  // namespace mdeditor::md
