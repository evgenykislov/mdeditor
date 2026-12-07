#include "markdown_preview.h"

#include <QAbstractTextDocumentLayout>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPalette>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextBlock>
#include <QWheelEvent>

#include <algorithm>
#include <iterator>

#include "core/document_io.h"
#include "core/markdown_parser.h"

namespace mdeditor {

MarkdownPreview::MarkdownPreview(QWidget* parent) : QTextBrowser(parent) {
    setObjectName(QStringLiteral("markdownPreview"));
    // Ссылки открываются самой панелью: относительный адрес означает файл
    // рядом с файлом Markdown.
    setOpenLinks(false);
    setOpenExternalLinks(false);
    connect(this, &QTextBrowser::anchorClicked, this, &MarkdownPreview::openLink);

    placeholder_ = new QLabel(this);
    placeholder_->setObjectName(QStringLiteral("previewPlaceholder"));
    placeholder_->setText(QStringLiteral("Результат разметки появится здесь,\n"
                                         "как только в редакторе появится текст."));
    placeholder_->setAlignment(Qt::AlignCenter);
    placeholder_->setWordWrap(true);
    QPalette palette = placeholder_->palette();
    palette.setColor(QPalette::WindowText, placeholder_->palette().color(QPalette::PlaceholderText));
    placeholder_->setPalette(palette);
    placeholder_->hide();

    style_ = defaultTextStyle();
}

void MarkdownPreview::showMarkdown(const QString& markdown, const QString& sourceDirectory) {
    markdown_ = markdown;
    sourceDirectory_ = sourceDirectory;
    render();
}

void MarkdownPreview::setStyle(const TextStyle& style) {
    style_ = style;
    render();
}

void MarkdownPreview::changeZoom(int steps) {
    const int zoom = std::clamp(zoom_ + steps, -6, 14);
    if (zoom == zoom_) return;
    zoom_ = zoom;
    render();
}

void MarkdownPreview::render() {
    placeholder_->setVisible(markdown_.trimmed().isEmpty());
    // Место, на которое смотрит читатель, остаётся в поле зрения.
    const int scroll = verticalScrollBar()->value();

    TextStyle style = style_;
    style.fontSize += zoom_;
    lineMap_.clear();
    auto made = DocumentIO::createPreviewDocument(markdown_, sourceDirectory_, style, &images_,
                                                  &lineMap_);
    setDocument(made.release());
    fitImages();

    // Вёрстка должна знать длину документа, прежде чем можно будет задать
    // позицию прокрутки.
    document()->documentLayout()->documentSize();
    verticalScrollBar()->setValue(scroll);
}

void MarkdownPreview::fitImages() {
    QTextDocument* shown = document();
    const qreal width = viewport()->width() - 2 * shown->documentMargin();
    fitImagesToWidth(*shown, width, viewport());
}

double MarkdownPreview::sourceLineAtViewportMiddle() const {
    if (lineMap_.empty()) return 0.0;
    const qreal y = verticalScrollBar()->value() + viewport()->height() / 2.0;
    // Блок, в который попала середина панели.
    const int position =
        document()->documentLayout()->hitTest(QPointF(1, y), Qt::FuzzyHit);
    const QTextBlock block = document()->findBlock(position);
    if (!block.isValid()) return 0.0;
    // Последняя запись карты, блок которой не дальше найденного.
    const auto record = std::prev(std::upper_bound(
        lineMap_.cbegin(), lineMap_.cend(), block.blockNumber(),
        [](int number, const auto& entry) { return number < entry.first; }));
    const QRectF rect = document()->documentLayout()->blockBoundingRect(
        document()->findBlockByNumber(record->first));
    // Строки до следующей записи принадлежат этому блоку, даже если часть
    // из них ушла в блоки без меток.
    const auto next = std::next(record);
    const double span = next != lineMap_.cend() ? next->second - record->second : 1.0;
    const qreal height = qMax(rect.height(), qreal(1));
    const qreal fraction = (y - rect.top()) / height;
    return record->second + span * std::clamp<double>(fraction, 0.0, 1.0);
}

void MarkdownPreview::centerOnSourceLine(double line) {
    if (lineMap_.empty()) return;
    // Последняя запись, чья строка не дальше заданной: строки блоков без
    // меток покрываются записью перед ними.
    const auto record = std::prev(std::upper_bound(
        lineMap_.cbegin(), lineMap_.cend(), line,
        [](double value, const auto& entry) { return value < entry.second; }));
    const int number = record->first;
    const QTextBlock block = document()->findBlockByNumber(number);
    if (!block.isValid()) return;
    // Следующая запись говорит, сколько строк исходника занимает блок.
    const auto next = std::next(record);
    const double span = next != lineMap_.cend()
                            ? std::max(double(next->second - record->second), 0.0)
                            : 0.0;
    const double position = span > 0.0 ? std::clamp((line - record->second) / span, 0.0, 1.0)
                                       : 0.0;
    const QRectF rect = document()->documentLayout()->blockBoundingRect(block);
    const qreal target = rect.top() + position * rect.height() - viewport()->height() / 2.0;
    verticalScrollBar()->setValue(qBound(0, qRound(target), verticalScrollBar()->maximum()));
}

void MarkdownPreview::resizeEvent(QResizeEvent* event) {
    QTextBrowser::resizeEvent(event);
    placeholder_->setGeometry(viewport()->rect().adjusted(24, 24, -24, -24));
    // Изображения подгоняются заново: панель стала шире или уже.
    fitImages();
}

void MarkdownPreview::wheelEvent(QWheelEvent* event) {
    // Колесо с Ctrl меняет размер текста.
    if (event->modifiers() & Qt::ControlModifier) {
        changeZoom(event->angleDelta().y() > 0 ? 1 : -1);
        event->accept();
        return;
    }
    QTextBrowser::wheelEvent(event);
}

void MarkdownPreview::openLink(const QUrl& link) {
    // Ссылки внутри документа не используются: в документе нет якорей.
    if (link.toString().startsWith(QLatin1Char('#'))) return;
    QUrl target = link;
    if (link.isRelative() && !sourceDirectory_.isEmpty()) {
        const QString path =
            QDir(sourceDirectory_).filePath(QUrl::fromPercentEncoding(link.toEncoded()));
        if (!QFileInfo::exists(path)) {
            QMessageBox::warning(this, QStringLiteral("Не удалось открыть ссылку"),
                                 QStringLiteral("Файл не найден:") + QStringLiteral("\n") + path);
            return;
        }
        target = QUrl::fromLocalFile(path);
    }
    if (!QDesktopServices::openUrl(target)) {
        QMessageBox::warning(this, QStringLiteral("Не удалось открыть ссылку"),
                             QStringLiteral("Системе не удалось открыть:") + QStringLiteral("\n") +
                                 link.toString());
    }
}

}  // namespace mdeditor
