#include "core/markdown_renderer.h"

#include <QChar>
#include <QStringList>

#include <cstddef>
#include <optional>
#include <vector>

#include "core/markdown_parser.h"
#include "core/markdown_structure.h"

namespace mdeditor {
namespace {

using md::Block;
using md::CellAlignment;
using md::Fence;
using md::HtmlBlockStart;
using md::InlineContext;
using md::LinkDefinitions;
using md::ListItem;
using md::TextBlock;
using md::isBlank;
using md::kMaxMarkerIndent;
using md::kTabWidth;

// Что рендереру нужно знать о блоках вокруг того, который он рендерит.
struct BlockStyle {
    const LinkDefinitions* links = nullptr;
    const MarkdownRenderOptions* options = nullptr;
    // Внутри элемента плотного списка абзацы не оборачиваются в <p>.
    bool tight = false;
    // Выводится перед первым текстом элемента: флажок задачи.
    QString leadingMarkup;
    // Какими получились отрендеренные блоки. Рендерер элемента списка
    // использует это, чтобы решить, куда внутри <li> идут разрывы строк.
    int blockCount = 0;
    bool onlyParagraphs = true;
    bool startsWithParagraph = false;
    bool endsWithParagraph = false;
    // Абсолютный номер строки исходника, которую здесь имеет lines[0]:
    // внутри цитаты и элемента списка строки перенумерованы.
    int lineBase = 0;
    // Куда записывать первые строки блоков. Пока списка нет, метки в HTML
    // не ставятся.
    std::vector<int>* blockStartLines = nullptr;
};

QString renderBlockSequence(const QStringList& lines, BlockStyle* style);

// Метка начала блока: невидимая и нулевой ширины. Она позволяет документу
// предпросмотра найти свои блоки, которым соответствуют строки исходника.
QString lineMarker(int line, const BlockStyle& style) {
    if (style.blockStartLines == nullptr) return QString();
    style.blockStartLines->push_back(style.lineBase + line);
    return kBlockMark;
}

InlineContext inlineContext(const BlockStyle& style) {
    InlineContext context;
    context.links = style.links;
    return context;
}

// "<tag>content</tag>", за которым следует разрыв строки.
QString element(const QString& tag, const QString& content) {
    return QStringLiteral("<") + tag + QStringLiteral(">") + content +
           QStringLiteral("</") + tag + QStringLiteral(">\n");
}

QString codeBlock(const QStringList& lines, const QString& language, BlockStyle* style = nullptr,
                  int firstLine = 0) {
    QString attributes;
    if (!language.isEmpty()) {
        attributes = QStringLiteral(" class=\"language-") + md::escapeHtml(language) +
                     QStringLiteral("\"");
    }
    QString text;
    if (!lines.isEmpty()) {
        // Каждая строка кода — блок своего собственного, поэтому у каждой
        // своя метка.
        QStringList marked;
        marked.reserve(lines.size());
        for (int index = 0; index < lines.size(); ++index) {
            marked << (style != nullptr ? lineMarker(firstLine + index, *style) : QString()) +
                          lines.at(index);
        }
        text = md::escapeHtml(marked.join(u'\n')) + QChar(u'\n');
    }
    return QStringLiteral("<pre><code") + attributes + QStringLiteral(">") + text +
           QStringLiteral("</code></pre>\n");
}

QString taskListMarker(bool checked, RenderTarget target) {
    // Движок форматированного текста Qt не умеет рисовать элементы <input>.
    if (target == RenderTarget::RichText) {
        return checked ? QStringLiteral("☑ ") : QStringLiteral("☐ ");
    }
    return QStringLiteral("<input ") + (checked ? QStringLiteral("checked=\"\" ") : QString()) +
           QStringLiteral("disabled=\"\" type=\"checkbox\"> ");
}

QString tableRow(const QString& tag, const std::vector<CellAlignment>& alignments,
                 const QStringList& cells, const InlineContext& context, BlockStyle* style = nullptr,
                 int rowLine = 0) {
    QString row = QStringLiteral("<tr>\n");
    for (std::size_t column = 0; column < alignments.size(); ++column) {
        // Строка с меньшим числом ячеек, чем в заголовке, дополняется пустыми ячейками.
        const QString content = static_cast<int>(column) < cells.size()
                                    ? md::renderInline(cells.at(static_cast<int>(column)),
                                                       context)
                                    : QString();
        QString attributes;
        switch (alignments[column]) {
        case CellAlignment::Left:
            attributes = QStringLiteral(" align=\"left\"");
            break;
        case CellAlignment::Center:
            attributes = QStringLiteral(" align=\"center\"");
            break;
        case CellAlignment::Right:
            attributes = QStringLiteral(" align=\"right\"");
            break;
        case CellAlignment::None:
            break;
        }
        // Каждая ячейка — блок своего собственного, и все ячейки строки
        // таблицы указывают на её строку исходника.
        const QString marker = style != nullptr ? lineMarker(rowLine, *style) : QString();
        row += QStringLiteral("<") + tag + attributes + QStringLiteral(">") + marker + content +
               QStringLiteral("</") + tag + QStringLiteral(">\n");
    }
    return row + QStringLiteral("</tr>\n");
}

// Первая строка блока — строка заголовков, вторая — строка-разделитель,
// остальные — строки таблицы.
QString renderTable(const QStringList& lines, int from, int end, BlockStyle* style) {
    const InlineContext context = inlineContext(*style);
    const QStringList header = md::splitTableRow(lines.at(from));
    const std::vector<CellAlignment> alignments =
        *md::matchTableDelimiterRow(lines.at(from + 1), header.size());
    QString html = QStringLiteral("<table>\n<thead>\n");
    html += tableRow(QStringLiteral("th"), alignments, header, context, style, from);
    html += QStringLiteral("</thead>\n");
    if (from + 2 < end) {
        html += QStringLiteral("<tbody>\n");
        for (int index = from + 2; index < end; ++index) {
            html += tableRow(QStringLiteral("td"), alignments, md::splitTableRow(lines.at(index)),
                             context, style, index);
        }
        html += QStringLiteral("</tbody>\n");
    }
    html += QStringLiteral("</table>\n");
    return html;
}

// Строки абзаца соединяются разрывами строк. Отступ строк не является
// частью текста.
QString joinParagraphLines(const QStringList& lines) {
    QString text;
    for (const QString& line : lines) {
        if (!text.isEmpty()) text += QChar(u'\n');
        text += md::stripLeadingWhitespace(line);
    }
    return text;
}

QString renderTextBlock(const QStringList& lines, int from, const TextBlock& block,
                        BlockStyle* style) {
    switch (block.kind) {
    case md::TextBlockKind::Definitions:
        // Определения ссылок не имеют вывода своего собственного.
        return QString();
    case md::TextBlockKind::Paragraph: {
        const QString text =
            md::renderInline(joinParagraphLines(lines.mid(from, block.end - from)),
                             inlineContext(*style));
        if (style->tight) {
            const QString markup = style->leadingMarkup;
            style->leadingMarkup.clear();
            return markup + text + QStringLiteral("\n");
        }
        QString html = QStringLiteral("<p>");
        if (!style->leadingMarkup.isEmpty()) {
            html += style->leadingMarkup;
            style->leadingMarkup.clear();
        }
        return html + lineMarker(from, *style) + text + QStringLiteral("</p>\n");
    }
    case md::TextBlockKind::SetextHeading:
        // Подчёркивание — последняя строка блока.
        return element(QStringLiteral("h%1").arg(block.headingLevel),
                       lineMarker(from, *style) +
                       md::renderInline(joinParagraphLines(lines.mid(from, block.end - from - 1)),
                                        inlineContext(*style)));
    case md::TextBlockKind::Table:
        return renderTable(lines, from, block.end, style);
    }
    return QString();
}

QString renderList(const QStringList& lines, int from, const Block& block,
                   const BlockStyle& style) {
    const md::ListMarker first = *md::matchListMarker(lines.at(from));

    // Список свободен, когда его элементы разделены пустыми строками или
    // элемент содержит блоки, разделённые пустой строкой.
    bool isLoose = false;
    for (const ListItem& item : block.items) isLoose |= item.blankLineBefore || item.blankLineInside;

    QString listTag = QStringLiteral("ul");
    QString attributes;
    if (first.ordered) {
        listTag = QStringLiteral("ol");
        if (first.number != 1) attributes = QStringLiteral(" start=\"%1\"").arg(first.number);
    }
    QString html = QStringLiteral("<") + listTag + attributes + QStringLiteral(">\n");
    // Номер строки исходника, на которой начинается очередной элемент.
    int line = from;
    for (const ListItem& item : block.items) {
        // Пустые строки перед элементом остаются за списком: они потреблены
        // сбором списка и не являются строками элемента.
        if (item.blankLineBefore) {
            while (line < lines.size() && md::isBlank(lines.at(line))) ++line;
        }
        const int itemFirstLine = line;
        BlockStyle itemStyle = style;
        itemStyle.tight = !isLoose;
        itemStyle.blockCount = 0;
        itemStyle.onlyParagraphs = true;
        itemStyle.startsWithParagraph = false;
        itemStyle.endsWithParagraph = false;
        itemStyle.lineBase = itemFirstLine;
        QStringList itemLines = item.lines;
        // Элемент списка задач начинается с флажка.
        if (const auto isChecked = md::matchTaskMarker(itemLines.first())) {
            itemLines.first() = md::stripLeadingWhitespace(itemLines.first().mid(3));
            itemStyle.leadingMarkup = taskListMarker(*isChecked, style.options->target);
        }
        QString body = renderBlockSequence(itemLines, &itemStyle);

        // Блочный элемент записывается на отдельных строках внутри элемента.
        // Текст абзаца плотного списка записывается сразу после <li>, и
        // </li> следует за ним на той же строке.
        const bool startsWithText = !isLoose && itemStyle.startsWithParagraph;
        if (!isLoose && itemStyle.endsWithParagraph) body.chop(1);
        const QString afterOpenTag = body.isEmpty() || startsWithText
                                         ? QString()
                                         : QStringLiteral("\n");
        // В плотном списке текст элемента идёт прямо внутри <li>: сам <li>
        // здесь и есть первый блок элемента. В свободном списке метки
        // ставят внутренние блоки, у которых строки свои.
        const QString marker = startsWithText ? lineMarker(0, itemStyle) : QString();
        html += QStringLiteral("<li>") + afterOpenTag + marker + itemStyle.leadingMarkup + body +
                QStringLiteral("</li>\n");
        // Строки элемента и пустые строки после него.
        line += static_cast<int>(item.lines.size()) + item.blankLinesAfter;
    }
    html += QStringLiteral("</") + listTag + QStringLiteral(">\n");
    return html;
}

QString renderBlock(const QStringList& lines, int from, const Block& block, BlockStyle* style) {
    const QString& line = lines.at(from);
    const QString content = line.mid(md::indentation(line));
    switch (block.kind) {
    case Block::Kind::IndentedCode:
        return codeBlock(md::indentedCodeLines(lines, from, block.end), QString(), style, from);
    case Block::Kind::Fence: {
        const Fence fence = *md::matchFence(line);
        const bool isClosed =
            block.end > from + 1 && md::isClosingFence(lines.at(block.end - 1), fence);
        QStringList body;
        const int contentEnd = block.end - (isClosed ? 1 : 0);
        for (int index = from + 1; index < contentEnd; ++index) {
            body << md::stripCodeIndentation(lines.at(index), fence.indent);
        }
        // Строка с информационной строкой ограждения не является строкой кода.
        return codeBlock(body, md::unescapeText(fence.infoString.section(u' ', 0, 0)), style,
                         from + 1);
    }
    case Block::Kind::Heading:
        return element(QStringLiteral("h%1").arg(md::matchHeading(content)->level),
                       lineMarker(from, *style) +
                       md::renderInline(md::matchHeading(content)->text, inlineContext(*style)));
    case Block::Kind::ThematicBreak:
        return QStringLiteral("<hr>\n");
    case Block::Kind::Quote: {
        BlockStyle innerStyle = *style;
        innerStyle.tight = false;
        innerStyle.leadingMarkup.clear();
        // Содержимое цитаты — те же строки исходника, только без маркеров.
        innerStyle.lineBase = style->lineBase + from;
        return QStringLiteral("<blockquote>\n") +
               renderBlockSequence(block.quoteLines, &innerStyle) +
               QStringLiteral("</blockquote>\n");
    }
    case Block::Kind::List:
        return renderList(lines, from, block, *style);
    case Block::Kind::Html:
        // Сырой HTML проходит через вывод без изменений.
        return QStringList(lines.mid(from, block.end - from)).join(u'\n') + QChar(u'\n');
    case Block::Kind::Text:
        return renderTextBlock(lines, from, block.text, style);
    }
    return QString();
}

QString renderBlockSequence(const QStringList& lines, BlockStyle* style) {
    QString html;
    int index = 0;
    while (index < lines.size()) {
        if (md::isBlank(lines.at(index))) {
            ++index;
            continue;
        }
        const Block block = md::nextBlock(lines, index);
        const bool isParagraph = block.kind == Block::Kind::Text &&
                                 block.text.kind == md::TextBlockKind::Paragraph;
        // Определения ссылок не имеют вывода: они не считаются.
        const bool hasOutput =
            block.kind != Block::Kind::Text || block.text.kind != md::TextBlockKind::Definitions;
        if (hasOutput) {
            if (style->blockCount == 0) style->startsWithParagraph = isParagraph;
            ++style->blockCount;
            style->onlyParagraphs &= isParagraph;
            style->endsWithParagraph = isParagraph;
        }
        html += renderBlock(lines, index, block, style);
        index = block.end;
    }
    return html;
}

// Строки текста Markdown. Разрывы строк всех видов становятся LF, а разрыв
// строки в самом конце текста не создаёт пустой строки.
QStringList splitLines(const QString& text) {
    QString normalized = text;
    if (normalized.startsWith(QChar(0xFEFF))) normalized.remove(0, 1);
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(u'\r', u'\n');
    QStringList lines = normalized.split(u'\n');
    if (lines.size() > 1 && lines.last().isEmpty()) lines.removeLast();
    return lines;
}

QString plainText(const QString& text) {
    InlineContext context;
    context.plainText = true;
    return md::renderInline(text, context);
}

}  // namespace

QString markdownToHtml(const QString& markdown, const MarkdownRenderOptions& options,
                       std::vector<int>* blockStartLines) {
    const QStringList lines = splitLines(markdown);
    // Определения ссылок собираются со всего документа заранее: ссылка
    // может идти раньше своего определения.
    const LinkDefinitions links = md::collectLinkDefinitions(lines);
    BlockStyle style;
    style.links = &links;
    style.options = &options;
    style.blockStartLines = blockStartLines;
    QString html = renderBlockSequence(lines, &style);
    // Только разрывы строк между блоками являются частью результата.
    while (html.endsWith(u'\n')) html.chop(1);
    return html;
}

QString documentTitle(const QString& markdown, const QString& fallback) {
    const QStringList lines = splitLines(markdown);
    std::optional<Fence> fence;
    for (int index = 0; index < lines.size(); ++index) {
        const QString& line = lines.at(index);
        if (fence) {
            if (md::isClosingFence(line, *fence)) fence.reset();
            continue;
        }
        if (md::isBlank(line)) continue;
        if (const auto opening = md::matchFence(line)) {
            fence = opening;
            continue;
        }
        const int indent = md::indentation(line);
        if (indent <= kMaxMarkerIndent && line.at(indent) == u'#') {
            if (const auto heading = md::matchHeading(line.mid(indent));
                heading && heading->level == 1 && !heading->text.isEmpty()) {
                return plainText(heading->text);
            }
        }
        // Строка, за которой следует строка из символов '=', — тоже заголовок
        // первого уровня.
        if (index + 1 < lines.size() && md::isSetextUnderline(lines.at(index + 1)) &&
            md::setextLevel(md::stripTrailing(lines.at(index + 1).mid(
                                 md::indentation(lines.at(index + 1))))) == 1 &&
            !md::isThematicBreak(line.mid(indent))) {
            return plainText(line.mid(indent));
        }
    }
    return fallback;
}

}  // namespace mdeditor
