#include "markdown_editor.h"

#include <QAbstractTextDocumentLayout>
#include <QFont>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QPalette>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCharFormat>

#include <algorithm>

#include "core/markdown_parser.h"

namespace mdeditor {

MarkdownEditor::MarkdownEditor(QWidget* parent) : QPlainTextEdit(parent) {
    setObjectName(QStringLiteral("markdownEditor"));
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSize(11);
    document()->setDefaultFont(font);
    // Одна позиция табуляции такой же ширины, как её считает структура Markdown: четыре колонки.
    setTabStopDistance(QFontMetricsF(font).horizontalAdvance(QStringLiteral("    ")));
    setPlaceholderText(QStringLiteral("Введите текст в формате Markdown…"));
    connect(this, &QPlainTextEdit::cursorPositionChanged, this,
            &MarkdownEditor::highlightCurrentLine);
    highlightCurrentLine();
}

void MarkdownEditor::keyPressEvent(QKeyEvent* event) {
    // Tab и Backtab меняют отступ текста вместо перемещения фокуса за
    // пределы редактора.
    if (event->key() == Qt::Key_Tab && !(event->modifiers() & Qt::ShiftModifier)) {
        indentBy(md::kTabWidth);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Backtab) {
        indentBy(-md::kTabWidth);
        event->accept();
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
}

void MarkdownEditor::indentBy(int columns) {
    const QTextCursor cursor = textCursor();
    // Сдвигаются все строки, которых касается выделение. Когда ничего не
    // выделено, это строка курсора.
    const int firstBlock = document()->findBlock(cursor.selectionStart()).blockNumber();
    const int lastBlock = document()->findBlock(cursor.selectionEnd()).blockNumber();
    QTextCursor line(document());
    line.beginEditBlock();
    for (int number = firstBlock; number <= lastBlock; ++number) {
        const QTextBlock block = document()->findBlockByNumber(number);
        line.setPosition(block.position());
        if (columns > 0) {
            line.insertText(QString(columns, QChar(u' ')));
        } else {
            // Уходит только отступ. Текст остаётся там, где был.
            const QString text = block.text();
            int spaces = 0;
            while (spaces < -columns && spaces < text.size() && text.at(spaces) == u' ') ++spaces;
            for (; spaces > 0; --spaces) line.deleteChar();
        }
    }
    line.endEditBlock();
}

void MarkdownEditor::highlightCurrentLine() {
    // Выделение текста должно оставаться видимым: строка рисуется под ним.
    QTextEdit::ExtraSelection line;
    line.format.setProperty(QTextFormat::FullWidthSelection, true);
    line.format.setBackground(palette().color(QPalette::AlternateBase));
    line.cursor = textCursor();
    line.cursor.clearSelection();
    setExtraSelections(QList<QTextEdit::ExtraSelection>{line});
}

double MarkdownEditor::sourceLineAtViewportMiddle() const {
    const QTextCursor cursor = cursorForPosition(QPoint(viewport()->width() / 2,
                                                        viewport()->height() / 2));
    const QTextBlock block = cursor.block();
    if (!block.isValid()) return 0.0;
    // Насколько середина окна ушла в высоту строки: сравнение с началом
    // строки в координатах окна, верное и для переносов, когда начало
    // строки ушло за край.
    QTextCursor start(block);
    const qreal height = qMax(blockBoundingRect(block).height(), qreal(1));
    const qreal fraction = (cursorRect(cursor).y() - cursorRect(start).y()) / height;
    return block.blockNumber() + std::clamp(fraction, 0.0, 1.0);
}

void MarkdownEditor::centerOnSourceLine(double line) {
    const int number = static_cast<int>(line);
    const QTextBlock block = document()->findBlockByNumber(number);
    if (!block.isValid()) return;
    const double fraction = line - number;
    // Прокрутка QPlainTextEdit идёт целыми строками: первой видимой
    // становится та, что на пол-окна выше заданной.
    const qreal lineHeight = qMax(blockBoundingRect(document()->firstBlock()).height(), qreal(1));
    const int visibleLines = qMax(1, qRound(viewport()->height() / lineHeight));
    const qreal first = number + fraction - visibleLines / 2.0;
    verticalScrollBar()->setValue(qBound(0, qRound(first), verticalScrollBar()->maximum()));
}

}  // namespace mdeditor
