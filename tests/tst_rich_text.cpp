#include "core/rich_text_document.h"

#include <QDir>
#include <QFile>
#include <QAbstractTextDocumentLayout>
#include <QImage>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextList>
#include <QTextObject>
#include <QTextTable>
#include <QUrl>

#include <QtTest>

using mdeditor::createRichTextDocument;
using mdeditor::defaultTextStyle;
using mdeditor::fitImagesToWidth;
using mdeditor::ImageCache;
using mdeditor::SourceLineMap;
using mdeditor::TextStyle;

namespace {

// Записывает картинку одного цвета. Возвращает нулевое изображение, когда
// файл не удаётся записать.
QImage writeImage(const QString& path, int width, int height) {
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(Qt::red);
    return image.save(path) ? image : QImage();
}

// Картинка, которую документ показывает для изображения с данным адресом.
// Она нулевая, когда у документа нет такой картинки.
QImage imageOf(const QTextDocument& document, const QString& address) {
    return document.resource(QTextDocument::ImageResource, QUrl(address)).value<QImage>();
}

// Форматы изображений документа в порядке текста.
QList<QTextImageFormat> imageFormats(const QTextDocument& document) {
    QList<QTextImageFormat> formats;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && it.fragment().charFormat().isImageFormat()) {
                formats << it.fragment().charFormat().toImageFormat();
            }
        }
    }
    return formats;
}

// Первое семейство шрифта формата, каким бы образом версия Qt его ни
// называла.
QString fontFamilyOf(const QTextCharFormat& format) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    return format.fontFamily();
#else
    // В Qt 6 семейства хранятся как QVariant.
    return format.fontFamilies().toStringList().value(0);
#endif
}

QTextBlock blockOfText(const QTextDocument& document, const QString& text) {
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (block.text() == text) return block;
    }
    return QTextBlock();
}

// Формат символа части документа, которая состоит из данного текста.
QTextCharFormat formatOfText(const QTextDocument& document, const QString& text) {
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && it.fragment().text() == text) {
                return it.fragment().charFormat();
            }
        }
    }
    return QTextCharFormat();
}

}  // namespace

// Документ, который показывает предпросмотр и который печатает экспорт в
// PDF: что движок форматированного текста Qt делает из текста Markdown.
class TestRichText : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(directory_.isValid()); }

    void headings();
    void codeBlock();
    void lists();
    void taskList();
    void blockQuote();
    void table();
    void inlineMarkup();
    void sourceLineMap();

    void loadsImages();
    void loadsImageOfPathWithSpaces();
    void leavesPlaceholderForMissingImage();
    void leavesRemoteImageAlone();
    void fitsWideImages();
    void fitsImagesForPrinter();
    void fittedImageFitsPageOfPrinter();
    void narrowImageKeepsSize();

    void imageCacheRemembersImage();
    void imageCacheShrinksHugeImage();
    void defaultStyleHasFonts();

private:
    QTemporaryDir directory_;
    const TextStyle style_ = defaultTextStyle();
};

void TestRichText::headings() {
    const auto document = createRichTextDocument(
        QStringLiteral("# Первый\n\n## Второй\n\nТекст"), QString(), style_, nullptr);
    const qreal textSize = style_.fontSize;

    const QTextCharFormat first = formatOfText(*document, QStringLiteral("Первый"));
    QCOMPARE(first.fontWeight(), int(QFont::Bold));
    QVERIFY(first.font().pointSizeF() > textSize);
    const QTextCharFormat second = formatOfText(*document, QStringLiteral("Второй"));
    QCOMPARE(second.fontWeight(), int(QFont::Bold));
    QVERIFY(second.font().pointSizeF() > textSize);
    QVERIFY(second.font().pointSizeF() < first.font().pointSizeF());

    const QTextCharFormat text = formatOfText(*document, QStringLiteral("Текст"));
    // У текста нет своего собственного шрифта: он берёт шрифт документа.
    QVERIFY(!text.hasProperty(QTextFormat::FontFamily));
    QCOMPARE(document->defaultFont().pointSizeF(), textSize);
    QCOMPARE(document->defaultFont().family(), style_.fontFamily);
}

void TestRichText::codeBlock() {
    const auto document = createRichTextDocument(
        QStringLiteral("```\nстрока 1\nстрока 2\n```"), QString(), style_, nullptr);
    // Каждая строка кода — строка своя, в шрифте кода.
    const QTextBlock first = blockOfText(*document, QStringLiteral("строка 1"));
    QVERIFY(first.isValid());
    QCOMPARE(fontFamilyOf(QTextCursor(first).charFormat()), style_.codeFontFamily);
    QVERIFY(blockOfText(*document, QStringLiteral("строка 2")).isValid());
}

void TestRichText::lists() {
    const auto document = createRichTextDocument(
        QStringLiteral("- первый\n- второй\n\n1. третий"), QString(), style_, nullptr);
    const QTextBlock first = blockOfText(*document, QStringLiteral("первый"));
    QVERIFY(first.isValid());
    QTextList* bullets = first.textList();
    QVERIFY(bullets != nullptr);
    QCOMPARE(bullets->count(), 2);
    QVERIFY(bullets->format().style() != QTextListFormat::ListDecimal);

    const QTextBlock third = blockOfText(*document, QStringLiteral("третий"));
    QVERIFY(third.isValid());
    QTextList* numbers = third.textList();
    QVERIFY(numbers != nullptr);
    QCOMPARE(numbers->format().style(), QTextListFormat::ListDecimal);
}

void TestRichText::taskList() {
    const auto document = createRichTextDocument(
        QStringLiteral("- [ ] купить хлеб\n- [x] сделать дело"), QString(), style_, nullptr);
    // Движок не может нарисовать коробку задачи, поэтому коробка стоит символом.
    QVERIFY(blockOfText(*document, QStringLiteral("☐ купить хлеб")).isValid());
    QVERIFY(blockOfText(*document, QStringLiteral("☑ сделать дело")).isValid());
}

void TestRichText::blockQuote() {
    const auto document =
        createRichTextDocument(QStringLiteral("> цитата"), QString(), style_, nullptr);
    const QTextBlock block = blockOfText(*document, QStringLiteral("цитата"));
    QVERIFY(block.isValid());
    // Цитата стоит отдельно от остального текста.
    QVERIFY(block.blockFormat().leftMargin() > 0);
}

void TestRichText::table() {
    const auto document = createRichTextDocument(
        QStringLiteral("| Имя | Значение |\n| :--- | ---: |\n| a | **1** |"), QString(),
        style_, nullptr);
    const QList<QTextFrame*> frames = document->rootFrame()->childFrames();
    QCOMPARE(frames.size(), 1);
    auto* table = qobject_cast<QTextTable*>(frames.first());
    QVERIFY(table != nullptr);
    QCOMPARE(table->rows(), 2);
    QCOMPARE(table->columns(), 2);
    QCOMPARE(table->cellAt(1, 0).firstCursorPosition().block().text(), QStringLiteral("a"));
    QCOMPARE(table->cellAt(1, 1).firstCursorPosition().block().text(), QStringLiteral("1"));
    // Разметка внутри ячейки тоже показывается.
    QCOMPARE(table->cellAt(1, 1).firstCursorPosition().charFormat().fontWeight(),
             int(QFont::Bold));

    // Колонки имеют выравнивание, которое запрашивает таблица.
    const auto alignment = [table](int row, int column) {
        // Здесь важен способ выравнивания, а не флаг, который говорит, что
        // выравнивание абсолютное.
        return table->cellAt(row, column).firstCursorPosition().blockFormat().alignment() &
               (Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter | Qt::AlignJustify);
    };
    QCOMPARE(alignment(0, 0), Qt::AlignLeft);
    QCOMPARE(alignment(1, 0), Qt::AlignLeft);
    QCOMPARE(alignment(0, 1), Qt::AlignRight);
    QCOMPARE(alignment(1, 1), Qt::AlignRight);
}

void TestRichText::inlineMarkup() {
    const auto document = createRichTextDocument(
        QStringLiteral("*курсив* **жирный** ~~зачёркнутый~~ [ссылка](/адрес) `код`"), QString(),
        style_, nullptr);
    QVERIFY(formatOfText(*document, QStringLiteral("курсив")).fontItalic());
    QCOMPARE(formatOfText(*document, QStringLiteral("жирный")).fontWeight(), int(QFont::Bold));
    QVERIFY(formatOfText(*document, QStringLiteral("зачёркнутый")).fontStrikeOut());
    // Адрес является значением атрибута: буквы вне ASCII записаны в нём кодами.
    QCOMPARE(formatOfText(*document, QStringLiteral("ссылка")).anchorHref(),
             QStringLiteral("/%D0%B0%D0%B4%D1%80%D0%B5%D1%81"));
    QCOMPARE(fontFamilyOf(formatOfText(*document, QStringLiteral("код"))), style_.codeFontFamily);
}

void TestRichText::sourceLineMap() {
    // Заголовок, абзац из двух строк, список, цитата и блок кода.
    const QString markdown = QStringLiteral(
        "# Заголовок\n"
        "\n"
        "Первая строка\n"
        "вторая строка\n"
        "\n"
        "- пункт один\n"
        "- пункт два\n"
        "\n"
        "> цитата\n"
        "\n"
        "```cpp\n"
        "int a;\n"
        "int b;\n"
        "```\n");
    SourceLineMap map;
    const auto document = createRichTextDocument(markdown, QString(), style_, nullptr, &map);
    QVERIFY(!map.empty());

    // Метки в тексте документа не остаются.
    QVERIFY(!document->toPlainText().contains(QStringLiteral("\u200B")));

    // Записи упорядочены по обоим числам.
    for (std::size_t index = 1; index < map.size(); ++index) {
        QVERIFY(map[index].first > map[index - 1].first);
        QVERIFY(map[index].second >= map[index - 1].second);
    }

    // Блок каждой записи содержит то, что сделано из его строки исходника.
    const auto textOfLine = [&map, &document](int line) {
        for (const auto& entry : map) {
            if (entry.second == line) return document->findBlockByNumber(entry.first).text();
        }
        return QString();
    };
    QCOMPARE(textOfLine(0), QStringLiteral("Заголовок"));
    QVERIFY(textOfLine(2).contains(QStringLiteral("Первая строка")));
    QVERIFY(textOfLine(2).contains(QStringLiteral("вторая строка")));
    QCOMPARE(textOfLine(5), QStringLiteral("пункт один"));
    QCOMPARE(textOfLine(6), QStringLiteral("пункт два"));
    QVERIFY(textOfLine(8).contains(QStringLiteral("цитата")));
    QCOMPARE(textOfLine(11), QStringLiteral("int a;"));
    QCOMPARE(textOfLine(12), QStringLiteral("int b;"));
}

void TestRichText::loadsImages() {
    QVERIFY(!writeImage(directory_.filePath(QStringLiteral("pic.png")), 37, 23).isNull());
    const auto document = createRichTextDocument(
        QStringLiteral("![x](pic.png)"), directory_.path(), style_, nullptr);
    QCOMPARE(imageOf(*document, QStringLiteral("pic.png")).size(), QSize(37, 23));
}

void TestRichText::loadsImageOfPathWithSpaces() {
    const QString folder = directory_.filePath(QStringLiteral("папка"));
    QVERIFY(QDir().mkpath(folder));
    QVERIFY(!writeImage(folder + QStringLiteral("/a b.png"), 5, 4).isNull());
    // Пробелы и буквы вне ASCII записаны в адресе кодами.
    const QString address = QStringLiteral("%D0%BF%D0%B0%D0%BF%D0%BA%D0%B0/a%20b.png");
    const auto document =
        createRichTextDocument(QStringLiteral("![x](%1)").arg(address), directory_.path(),
                               style_, nullptr);
    QVERIFY(!imageOf(*document, address).isNull());
}

void TestRichText::leavesPlaceholderForMissingImage() {
    const auto document = createRichTextDocument(
        QStringLiteral("![x](нет-файла.png)"), directory_.path(), style_, nullptr);
    // Документ сохраняет место изображения: движок показывает там свой собственный знак.
    QCOMPARE(imageFormats(*document).size(), 1);
    QVERIFY(imageOf(*document, QStringLiteral("нет-файла.png")).isNull());
}

void TestRichText::leavesRemoteImageAlone() {
    // Программа не ходит в сеть за изображениями.
    const QString address = QStringLiteral("https://example.com/x.png");
    const auto document =
        createRichTextDocument(QStringLiteral("![x](%1)").arg(address), directory_.path(),
                               style_, nullptr);
    QVERIFY(imageOf(*document, address).isNull());
}

void TestRichText::fitsWideImages() {
    const QString directory = directory_.path();
    QVERIFY(!writeImage(directory + QStringLiteral("/wide.png"), 500, 100).isNull());
    QVERIFY(!writeImage(directory + QStringLiteral("/narrow.png"), 100, 50).isNull());
    const auto document = createRichTextDocument(
        QStringLiteral("![a](wide.png)\n\n![b](narrow.png)"), directory, style_, nullptr);

    fitImagesToWidth(*document, 300);

    const QList<QTextImageFormat> formats = imageFormats(*document);
    QCOMPARE(formats.size(), 2);
    // Широкое изображение сужается. Его пропорции сохраняются.
    QCOMPARE(formats.at(0).width(), 300.0);
    QCOMPARE(formats.at(0).height(), 60.0);
    // Узкое изображение остаётся как есть.
    QVERIFY(!formats.at(1).hasProperty(QTextFormat::ImageWidth));
}

void TestRichText::fitsImagesForPrinter() {
    // У страницы PDF гораздо больше точек, чем пикселей у экрана на том же
    // месте: небольшое изображение может быть шире страницы. Устройство,
    // которое будет рисовать документ, говорит, насколько больше там пиксель.
    const QString directory = directory_.path();
    QVERIFY(!writeImage(directory + QStringLiteral("/i.png"), 100, 50).isNull());
    const auto document =
        createRichTextDocument(QStringLiteral("![x](i.png)"), directory, style_, nullptr);

    QPdfWriter pdf(directory + QStringLiteral("/page.pdf"));
    pdf.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                  QMarginsF(2, 2, 2, 2), QPageLayout::Millimeter));
    const qreal pageWidth = pdf.pageLayout().paintRectPixels(pdf.resolution()).width();
    fitImagesToWidth(*document, 300, &pdf);

    // Свёрстанное для того же устройства изображение имеет ширину 300 точек
    // и сохраняет свои пропорции.
    document->documentLayout()->setPaintDevice(&pdf);
    document->setPageSize(QSizeF(pageWidth, 1000000));
    const QTextLine line = document->begin().layout()->lineAt(0);
    QVERIFY(qAbs(line.naturalTextWidth() - 300.0) < 0.5);
    const QList<QTextImageFormat> formats = imageFormats(*document);
    QCOMPARE(formats.size(), 1);
    QVERIFY(qAbs(formats.first().height() / formats.first().width() - 0.5) < 0.001);
}

void TestRichText::fittedImageFitsPageOfPrinter() {
    // Изображение подгоняется под ширину, которую имеет текст страницы.
    const QString directory = directory_.path();
    QVERIFY(!writeImage(directory + QStringLiteral("/wide.png"), 4000, 600).isNull());
    const auto document =
        createRichTextDocument(QStringLiteral("![x](wide.png)"), directory, style_, nullptr);

    QPdfWriter pdf(directory + QStringLiteral("/page.pdf"));
    pdf.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                  QMarginsF(2, 2, 2, 2), QPageLayout::Millimeter));
    const qreal pageWidth = pdf.pageLayout().paintRectPixels(pdf.resolution()).width();
    const qreal textWidth = pageWidth - 2 * ((2.0 / 2.54) * pdf.resolution());
    fitImagesToWidth(*document, textWidth, &pdf);

    // Движок верстает документ для страницы так, как это делает печать.
    document->documentLayout()->setPaintDevice(&pdf);
    document->setPageSize(QSizeF(pageWidth, 1000000));
    const QTextBlock block = blockOfText(*document, QString(QChar::ObjectReplacementCharacter));
    QVERIFY(block.isValid());
    // Изображение занимает целую строку: естественная ширина строки — его ширина.
    const qreal imageWidth = block.layout()->lineAt(0).naturalTextWidth();
    // Изображение не выходит ни за текст страницы, ни от её краёв.
    QVERIFY2(imageWidth <= textWidth,
             qPrintable(QStringLiteral("Изображение имеет ширину %1, текст страницы — %2.")
                            .arg(imageWidth)
                            .arg(textWidth)));
    QVERIFY(imageWidth > textWidth * 0.95);
}

void TestRichText::narrowImageKeepsSize() {
    const QString directory = directory_.path();
    QVERIFY(!writeImage(directory + QStringLiteral("/i.png"), 100, 50).isNull());
    const auto document =
        createRichTextDocument(QStringLiteral("![x](i.png)"), directory, style_, nullptr);

    // Изображение помещается: у него нет собственного размера.
    fitImagesToWidth(*document, 300);
    QVERIFY(!imageFormats(*document).first().hasProperty(QTextFormat::ImageWidth));

    // Панель становится узкой: изображение уменьшается.
    fitImagesToWidth(*document, 50);
    QCOMPARE(imageFormats(*document).first().width(), 50.0);
    QCOMPARE(imageFormats(*document).first().height(), 25.0);

    // Панель снова становится широкой: изображение снова само по себе.
    fitImagesToWidth(*document, 300);
    QVERIFY(!imageFormats(*document).first().hasProperty(QTextFormat::ImageWidth));
}

void TestRichText::imageCacheRemembersImage() {
    const QString path = directory_.filePath(QStringLiteral("i.png"));
    QVERIFY(!writeImage(path, 8, 6).isNull());

    ImageCache cache;
    QVERIFY(!cache.image(path).isNull());
    // Файл читается один раз: картинка остаётся в памяти программы.
    QVERIFY(QFile::remove(path));
    QVERIFY(!cache.image(path).isNull());

    cache.clear();
    QVERIFY(cache.image(path).isNull());
}

void TestRichText::imageCacheShrinksHugeImage() {
    const QString path = directory_.filePath(QStringLiteral("huge.png"));
    QVERIFY(!writeImage(path, 5000, 200).isNull());
    // Картинка из тысяч пикселей уменьшается: экран не может показать
    // больше, а целая картинка заняла бы много памяти.
    const QImage image = ImageCache().image(path);
    QVERIFY(image.width() <= 4096);
    QVERIFY(qAbs(image.height() - image.width() * 200 / 5000) <= 1);
}

void TestRichText::defaultStyleHasFonts() {
    QVERIFY(!style_.fontFamily.isEmpty());
    QVERIFY(!style_.codeFontFamily.isEmpty());
    QVERIFY(style_.fontSize > 0);
}

QTEST_MAIN(TestRichText)
#include "tst_rich_text.moc"
