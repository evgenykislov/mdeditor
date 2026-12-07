#include "core/rich_text_document.h"

#include <QAbstractTextDocumentLayout>
#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImageReader>
#include <QPaintDevice>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextImageFormat>
#include <QTextLayout>
#include <QUrl>

#include "core/html_page.h"
#include "core/markdown_parser.h"
#include "core/markdown_renderer.h"

namespace mdeditor {
namespace {

// Изображения с большей стороной больше этого сжимаются при загрузке: ни
// предпросмотр, ни страница не могут показать больше деталей, а целое
// изображение заняло бы много памяти.
constexpr int kMaxImageSide = 4096;

// Кэш не растёт сверх этого числа изображений: затем он начинается заново.
constexpr int kMaxCachedImages = 200;

QImage readImage(const QString& path) {
    QImageReader reader(path);
    const QSize size = reader.size();
    if (size.isValid() && (size.width() > kMaxImageSide || size.height() > kMaxImageSide)) {
        reader.setScaledSize(size.scaled(kMaxImageSide, kMaxImageSide, Qt::KeepAspectRatio));
    }
    return reader.read();
}

// Файл, в котором находится изображение документа. Возвращает пустую
// строку, когда адрес не указывает на локальный файл.
QString imagePath(const QString& address, const QString& sourceDirectory) {
    // Абсолютный путь берётся как есть: в Windows он начинается с буквы
    // диска, которая выглядит как схема адреса.
    const QString path = QUrl::fromPercentEncoding(address.toUtf8());
    if (QDir::isAbsolutePath(path)) return path;
    const QUrl url(address);
    if (url.scheme() == QLatin1String("file")) return url.toLocalFile();
    // Адрес со схемой, например https:, не является локальным файлом.
    if (!url.scheme().isEmpty()) return QString();
    if (sourceDirectory.isEmpty()) return path;
    return QDir(sourceDirectory).filePath(path);
}

// Даёт документу его изображения. Движок показывает заполнитель для
// изображения, которое не удаётся загрузить.
void loadImages(QTextDocument& document, const QString& sourceDirectory, ImageCache* images) {
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !fragment.charFormat().isImageFormat()) continue;
            const QTextImageFormat format = fragment.charFormat().toImageFormat();
            const QString path = imagePath(format.name(), sourceDirectory);
            if (path.isEmpty()) continue;
            const QImage image = images->image(path);
            if (!image.isNull()) {
                document.addResource(QTextDocument::ImageResource, QUrl(format.name()), image);
            }
        }
    }
}

// Спаривает метки начала блоков со строками исходника и убирает метки из
// текста документа. Метки идут в документе в том же порядке, в каком
// рендерер записывал строки: k-я метка говорит о k-й строке. Блок без метки
// (например, внутренность сырого HTML) просто не попадает в карту.
void pairBlocksToLines(QTextDocument& document, const std::vector<int>& blockStartLines,
                       SourceLineMap* lineMap) {
    // Позиции меток собираются заранее: удаление с конца не сдвигает ещё
    // не удалённые метки.
    std::vector<int> marks;
    lineMap->clear();
    int found = 0;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (block.text().startsWith(kBlockMark)) {
            marks.push_back(block.position());
            if (found < static_cast<int>(blockStartLines.size())) {
                lineMap->emplace_back(block.blockNumber(), blockStartLines[found]);
            }
            ++found;
        }
    }
    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    for (int index = static_cast<int>(marks.size()) - 1; index >= 0; --index) {
        cursor.setPosition(marks[static_cast<std::size_t>(index)]);
        cursor.setPosition(marks[static_cast<std::size_t>(index)] + kBlockMark.size(),
                           QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    cursor.endEditBlock();
}

}  // namespace

QImage ImageCache::image(const QString& path) {
    const auto found = images_.constFind(path);
    if (found != images_.constEnd()) return found.value();
    if (images_.size() >= kMaxCachedImages) images_.clear();
    const QImage image = readImage(path);
    images_.insert(path, image);
    return image;
}

void ImageCache::clear() { images_.clear(); }

TextStyle defaultTextStyle() {
    TextStyle style;
    style.fontFamily = QGuiApplication::font().family();
    style.codeFontFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    return style;
}

std::unique_ptr<QTextDocument> createRichTextDocument(const QString& markdown,
                                                       const QString& sourceDirectory,
                                                       const TextStyle& style,
                                                       ImageCache* images,
                                                       SourceLineMap* lineMap) {
    auto document = std::make_unique<QTextDocument>();
    // Документ создаётся заново при каждом изменении текста, поэтому история
    // отмены ему не нужна.
    document->setUndoRedoEnabled(false);
    QFont font(style.fontFamily);
    font.setPointSizeF(style.fontSize > 0 ? style.fontSize : 11.0);
    document->setDefaultFont(font);
    // Таблица стилей должна быть установлена до HTML: она используется, пока HTML читается.
    document->setDefaultStyleSheet(richTextStyleSheet(style.codeFontFamily));
    std::vector<int> blockStartLines;
    document->setHtml(markdownToHtml(markdown, MarkdownRenderOptions{RenderTarget::RichText},
                                     lineMap != nullptr ? &blockStartLines : nullptr));
    // Метки в тексте документа не остаются: по ним блоки спариваются со
    // строками исходника, и метки убираются.
    if (lineMap != nullptr) pairBlocksToLines(*document, blockStartLines, lineMap);
    // Без собственного кэша документ загружает изображения и забывает их.
    ImageCache ownCache;
    loadImages(*document, sourceDirectory, images != nullptr ? images : &ownCache);
    return document;
}

namespace {

// Сколько единиц устройства занимает один пиксель изображения в документе,
// который устройство рисует. Движок Qt решает это по разрешению устройства,
// поэтому вместо вычисления это выясняется вёрсткой картинки известного
// размера для устройства.
qreal imageUnit(QPaintDevice& device, qreal availableWidth) {
    QImage probe(2, 2, QImage::Format_ARGB32);
    probe.fill(Qt::black);
    QTextDocument document;
    document.setHtml(QStringLiteral("<p><img src=\"probe\"></p>"));
    document.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("probe")), probe);
    constexpr qreal kProbeWidth = 100.0;
    QTextCursor cursor(&document);
    cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    QTextImageFormat format = cursor.charFormat().toImageFormat();
    format.setWidth(kProbeWidth);
    format.setHeight(kProbeWidth);
    cursor.setCharFormat(format);

    document.documentLayout()->setPaintDevice(&device);
    document.setPageSize(QSizeF(availableWidth, 1000000));
    return document.firstBlock().layout()->lineAt(0).naturalTextWidth() / kProbeWidth;
}

}  // namespace

void fitImagesToWidth(QTextDocument& document, qreal width, QPaintDevice* device) {
    if (width <= 0) return;
    // На экране один пиксель изображения — одна единица ширины.
    const qreal scale = device != nullptr ? imageUnit(*device, width) : 1.0;
    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !fragment.charFormat().isImageFormat()) continue;
            const QTextFormat format = fragment.charFormat();
            const QTextImageFormat image = format.toImageFormat();
            const QImage pixmap =
                document.resource(QTextDocument::ImageResource, QUrl(image.name())).value<QImage>();
            if (pixmap.isNull() || pixmap.width() == 0) continue;

            QTextImageFormat fitted = image;
            if (pixmap.width() * scale > width) {
                // Размер изображения в документе указан в пикселях, а
                // движок делает из него столько единиц, сколько он делает
                // из пикселя.
                const qreal widthInPixels = width / scale;
                fitted.setWidth(widthInPixels);
                fitted.setHeight(widthInPixels * pixmap.height() / pixmap.width());
            } else {
                // Изображение помещается: оно показывается в своём
                // естественном размере.
                fitted.clearProperty(QTextFormat::ImageWidth);
                fitted.clearProperty(QTextFormat::ImageHeight);
            }
            if (static_cast<const QTextFormat&>(fitted) != format) {
                cursor.setPosition(fragment.position());
                cursor.setPosition(fragment.position() + 1, QTextCursor::KeepAnchor);
                cursor.setCharFormat(fitted);
            }
        }
    }
    cursor.endEditBlock();
}

}  // namespace mdeditor
