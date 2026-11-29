#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <optional>
#include <vector>

#include "core/markdown_renderer.h"

// Внутренние объявления, общие для единиц трансляции конвертера Markdown.
// Этот заголовок не входит в интерфейс библиотеки core.
namespace mdeditor::md {

// Ширина позиции табуляции в колонках.
constexpr int kTabWidth = 4;

// Маркеры блоков распознаются, только когда строка сдвинута не более чем на
// это число колонок.
constexpr int kMaxMarkerIndent = 3;

struct LinkDefinition {
    QString destination;
    QString title;
};

// Определения ссылок, упорядоченные по нормализованной метке.
using LinkDefinitions = QHash<QString, LinkDefinition>;

struct InlineContext {
    const LinkDefinitions* links = nullptr;
    // Когда установлено, вся разметка убирается и получается только чистый текст.
    bool plainText = false;
};

// Строки: markdown_block.cpp.
bool isBlank(const QString& line);
int indentation(const QString& line);
// Строка без первых колонок её отступа. Оставшийся отступ возвращается
// пробелами, чтобы позиции табуляции строки не сдвигались, когда текст
// уходит вглубь структуры документа.
QString stripColumns(const QString& line, int columns);
// То же для содержимого блока кода, где табуляция — часть содержимого
// и остаётся как есть.
QString stripCodeIndentation(const QString& line, int columns);
QString stripLeadingWhitespace(const QString& line);
QString stripTrailing(const QString& line);

// Текст, сущности, экранирование и адреса: markdown_inline_scan.cpp.
// Символы, имеющие в HTML специальное значение, заменяются символьными
// ссылками. Это верно и для текста, и для значений атрибутов.
QString escapeHtml(const QString& text);
// Адрес ссылки в том виде, какой принимает атрибут href: символы, которым
// там нельзя быть, закодированы процентами.
QString encodeUrl(const QString& url);
// Текст без экранирования обратной косой чертой и с раскрытыми символьными ссылками.
QString unescapeText(const QString& text);
// Адрес и заголовок ссылки, как они были написаны, приведённые в порядок.
QString cleanUrl(const QString& url);
QString cleanTitle(const QString& title);
int tagNameLength(const QString& text, int position);
// Возвращает индекс сразу после конструкции сырого HTML, которая начинается
// с '<' в позиции position (тег, комментарий, инструкция обработки,
// объявление или секция CDATA), или -1, когда её нет.
int htmlTagEnd(const QString& text, int position);
// Возвращает индекс цепочки обратных кавычек, которая закрывает фрагмент
// кода, начинающийся с цепочки из runLength обратных кавычек, или -1, когда
// закрывающей цепочки нет.
int codeSpanEnd(const QString& text, int from, int runLength);
// Текст с разметкой в виде HTML, либо в виде чистого текста, когда этого
// требует контекст.
QString renderInline(const QString& text, const InlineContext& context);

// Определения ссылок: markdown_link.cpp.
// Сколько первых строк lines[from..to) занимают определения ссылок.
int leadingDefinitionLines(const QStringList& lines, int from, int to);
// Добавляет определения ссылок, которыми начинаются строки.
void addLeadingDefinitions(const QStringList& lines, int from, int to,
                           LinkDefinitions* definitions);
// Определения всего документа. Они ищутся и внутри контейнеров, но не внутри
// блоков кода.
LinkDefinitions collectLinkDefinitions(const QStringList& lines);

// Распознавание блоков: markdown_block.cpp.
struct Fence {
    QChar marker;
    int length = 0;
    int indent = 0;
    QString infoString;
};
std::optional<Fence> matchFence(const QString& line);
bool isClosingFence(const QString& line, const Fence& fence);

struct Heading {
    int level = 0;
    QString text;
};
std::optional<Heading> matchHeading(const QString& content);
// Уровень подчёркивания заголовка Setext, или 0, когда содержимое им не является.
int setextLevel(const QString& content);
// Является ли строка подчёркиванием заголовка Setext.
bool isSetextUnderline(const QString& line);
bool isThematicBreak(const QString& content);
bool isQuoteLine(const QString& line);

struct ListMarker {
    bool ordered = false;
    QChar bullet;     // Неупорядоченные списки.
    QChar delimiter;  // Упорядоченные списки: '.' или ')'.
    int number = 0;   // Упорядоченные списки.
    int indent = 0;   // Колонки перед маркером.
    int end = 0;      // Индекс сразу после маркера.
    // Колонки, которые убираются у строк, принадлежащих элементу.
    int contentIndent = 0;
};
std::optional<ListMarker> matchListMarker(const QString& line);
bool isSameList(const ListMarker& first, const ListMarker& other);
// Может ли элемент списка прервать абзац над ним: элемент упорядоченного
// списка может это сделать, только когда он пронумерован единицей, и первая
// строка элемента не может быть пустой.
bool canInterruptParagraph(const ListMarker& marker, const QString& line);
// Начинает ли строка элемент списка задач: "[ ]" или "[x]", за которыми
// следует пробельный символ. Результат говорит, выполнена ли задача.
std::optional<bool> matchTaskMarker(const QString& line);

enum class HtmlBlock {
    None,
    Comment,
    ProcessingInstruction,
    Cdata,
    Declaration,
    RawText,     // <script>, <pre>, <style> или <textarea>: заканчивается закрывающим тегом.
    Structural,  // Блочный тег: заканчивается пустой строкой.
    Other,       // Любой другой тег в одиночестве на строке: заканчивается пустой строкой.
};
struct HtmlBlockStart {
    HtmlBlock kind = HtmlBlock::None;
    QString endMarker;  // Пустой для блоков, которые заканчиваются пустой строкой.
};
HtmlBlockStart matchHtmlBlock(const QString& content);
int htmlBlockEnd(const QStringList& lines, int from, int to, const HtmlBlockStart& start);

// Начинает ли строка блок своего собственного, так что она не может быть
// ленивой строкой продолжения абзаца.
bool startsBlock(const QString& line);
// Заканчивает ли строка абзац над ней, начиная новый блок.
bool interruptsParagraph(const QString& line);
int indentedCodeEnd(const QStringList& lines, int from, int to);
QStringList indentedCodeLines(const QStringList& lines, int from, int to);

// Таблицы: markdown_table.cpp.
enum class CellAlignment { None, Left, Center, Right };
QStringList splitTableRow(const QString& line);
// Строка-разделитель таблицы: ячейки из дефисов с необязательными двоеточиями.
// Число ячеек должно быть равно columnCount.
std::optional<std::vector<CellAlignment>> matchTableDelimiterRow(const QString& line,
                                                                 int columnCount);

}  // namespace mdeditor::md
