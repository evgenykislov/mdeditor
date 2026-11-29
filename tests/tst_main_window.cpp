#include "dialog_script.h"
#include "gui/main_window.h"
#include "gui/markdown_editor.h"
#include "gui/markdown_preview.h"

#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QKeyEvent>
#include <QLabel>
#include <QSplitter>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>

#include <QtTest>

#include <memory>

#include "core/document_io.h"

using mdeditor::DocumentIO;
using mdeditor::MarkdownEditor;
using mdeditor::MainWindow;
using mdeditor::MarkdownPreview;

namespace {

// Посылает клавишу виджету так, как это делала бы клавиатура. Виджету не
// обязательно иметь фокус.
void pressKey(QWidget* widget, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(widget, &press);
    QApplication::sendEvent(widget, &release);
}

// Блок документа, который состоит из текста. Он недопустимый, когда такого нет.
QTextBlock blockOfText(const QTextDocument& document, const QString& text) {
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (block.text() == text) return block;
    }
    return QTextBlock();
}

// Формат символа части документа, которая состоит из текста.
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

QString readBytes(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

}  // namespace

// Окно программы: что пользователь видит и делает.
class TestMainWindow : public QObject {
    Q_OBJECT

private slots:
    // Каждый тест получает своё собственное окно и свой собственный каталог:
    // файлы одного теста не могут встать на пути другого.
    void init();
    void cleanup();

    void windowHasTwoPanels();
    void newDocumentIsEmpty();
    void previewFollowsText();
    void previewShowsMarkup();
    void previewIsEmptyWhenTextIsDeleted();
    void typingMarksDocumentModified();
    void tabIndentsLines();
    void backtabRemovesIndentation();
    void cursorPositionIsShown();

    void saveAsksForFileAndWritesIt();
    void saveAddsExtension();
    void saveAgainNeedsNoDialog();
    void saveAsWritesAnotherFile();
    void cancelledSaveChangesNothing();
    void failedSaveIsReported();

    void openReadsFile();
    void openOfMissingFileIsReported();

    void newDocumentAsksAboutUnsavedChanges();
    void closeAsksAboutUnsavedChanges();

    void exportHtmlWritesPage();
    void exportPdfWritesFile();
    void cancelledExportWritesNothing();

    void previewOpensLinks();

private:
    QAction* action(const QString& name) const {
        return window_->findChild<QAction*>(name);
    }
    MarkdownEditor* editor() const { return window_->editor(); }
    MarkdownPreview* preview() const { return window_->preview(); }
    // Путь внутри каталога теста.
    QString fileName(const QString& name) const { return directory_->filePath(name); }
    // Кладёт текст в редактор так, как он появляется, когда его набирает
    // пользователь. В отличие от setPlainText, это делает документ
    // изменённым.
    void typeText(const QString& text) { editor()->insertPlainText(text); }
    // Есть ли у документа предпросмотра блок с текстом.
    bool showsBlock(const QString& text) const {
        return blockOfText(*preview()->document(), text).isValid();
    }
    // Что строка состояния говорит о месте курсора.
    QString positionText() const {
        for (QLabel* label : window_->statusBar()->findChildren<QLabel*>()) {
            if (label->text().startsWith(QStringLiteral("Строка"))) return label->text();
        }
        return QString();
    }

    std::unique_ptr<QTemporaryDir> directory_;
    MainWindow* window_ = nullptr;
    DialogScript* dialogs_ = nullptr;
};

void TestMainWindow::init() {
    directory_ = std::make_unique<QTemporaryDir>();
    QVERIFY(directory_->isValid());
    window_ = new MainWindow;
    dialogs_ = new DialogScript(window_);
    dialogs_->arm();
    window_->show();
    QVERIFY(QTest::qWaitForWindowExposed(window_));
}

void TestMainWindow::cleanup() {
    const bool unexpected = dialogs_->sawUnexpected();
    delete window_;
    directory_.reset();
    QVERIFY2(!unexpected, "Открылся диалог, которого тест не ожидал.");
}

void TestMainWindow::windowHasTwoPanels() {
    // Редактор слева, а предпросмотр справа: в окне и на экране.
    auto* splitter = window_->findChild<QSplitter*>();
    QVERIFY(splitter != nullptr);
    QCOMPARE(splitter->orientation(), Qt::Horizontal);
    QCOMPARE(splitter->indexOf(editor()), 0);
    QCOMPARE(splitter->indexOf(preview()), 1);
    QVERIFY(!splitter->childrenCollapsible());

    QVERIFY(editor()->isVisible());
    QVERIFY(preview()->isVisible());
    QVERIFY(editor()->geometry().right() < preview()->geometry().left());
    QVERIFY(editor()->isReadOnly() == false);
    QVERIFY(preview()->isReadOnly());
}

void TestMainWindow::newDocumentIsEmpty() {
    QVERIFY(editor()->toPlainText().isEmpty());
    // У нового документа ничего не сохранено, но он и не изменён.
    QVERIFY(window_->filePath().isEmpty());
    QVERIFY(!window_->isWindowModified());
    // [*] в заголовке — место метки документа, который не сохранён.
    QVERIFY(window_->windowTitle().remove(QStringLiteral("[*]")) ==
            QStringLiteral("Безымянный документ.md — mdeditor"));

    // Предпросмотр говорит, что он ждёт текст.
    auto* placeholder = window_->findChild<QLabel*>(QStringLiteral("previewPlaceholder"));
    QVERIFY(placeholder != nullptr);
    QVERIFY(placeholder->isVisible());
    QVERIFY(preview()->document()->isEmpty());
}

void TestMainWindow::previewFollowsText() {
    editor()->insertPlainText(QStringLiteral("# Заголовок"));
    // Предпросмотр ждёт паузы в наборе. Проверка тоже ждёт.
    QTRY_VERIFY(showsBlock(QStringLiteral("Заголовок")));

    // Текст продолжается: предпросмотр следует за ним.
    editor()->moveCursor(QTextCursor::End);
    editor()->insertPlainText(QStringLiteral("\n\nПервый абзац."));
    QTRY_VERIFY(showsBlock(QStringLiteral("Первый абзац.")));
    QVERIFY(showsBlock(QStringLiteral("Заголовок")));

    // Изменение внутри строки тоже показывается.
    editor()->moveCursor(QTextCursor::End);
    editor()->insertPlainText(QStringLiteral(" И ещё."));
    QTRY_VERIFY(showsBlock(QStringLiteral("Первый абзац. И ещё.")));
}

void TestMainWindow::previewShowsMarkup() {
    editor()->setPlainText(QStringLiteral(
        "# Заголовок\n\n**жирный** текст\n\n- пункт\n\n> цитата\n\n| a |\n| - |\n| b |"));
    QTRY_VERIFY(showsBlock(QStringLiteral("Заголовок")));

    // Заголовок жирный и крупнее текста.
    const QTextCharFormat heading =
        formatOfText(*preview()->document(), QStringLiteral("Заголовок"));
    QCOMPARE(heading.fontWeight(), int(QFont::Bold));
    const QTextCharFormat text = formatOfText(*preview()->document(), QStringLiteral("текст"));
    QVERIFY(heading.font().pointSizeF() > text.font().pointSizeF());

    QCOMPARE(formatOfText(*preview()->document(), QStringLiteral("жирный")).fontWeight(),
             int(QFont::Bold));
    QVERIFY(blockOfText(*preview()->document(), QStringLiteral("пункт")).textList() != nullptr);
    QVERIFY(blockOfText(*preview()->document(), QStringLiteral("цитата"))
                .blockFormat()
                .leftMargin() > 0);
    const QList<QTextFrame*> frames = preview()->document()->rootFrame()->childFrames();
    QCOMPARE(frames.size(), 1);
    QVERIFY(qobject_cast<QTextTable*>(frames.first()) != nullptr);
    // Сами символы разметки не показываются.
    QVERIFY(!showsBlock(QStringLiteral("# Заголовок")));
    QVERIFY(!showsBlock(QStringLiteral("**жирный** текст")));
}

void TestMainWindow::previewIsEmptyWhenTextIsDeleted() {
    editor()->setPlainText(QStringLiteral("текст"));
    QTRY_VERIFY(showsBlock(QStringLiteral("текст")));
    auto* placeholder = window_->findChild<QLabel*>(QStringLiteral("previewPlaceholder"));
    QVERIFY(!placeholder->isVisible());

    editor()->clear();
    QTRY_VERIFY(placeholder->isVisible());
    QVERIFY(preview()->document()->isEmpty());
}

void TestMainWindow::typingMarksDocumentModified() {
    QVERIFY(!window_->isWindowModified());
    editor()->insertPlainText(QStringLiteral("текст"));
    // Заголовок показывает метку документа, у которого есть несохранённые изменения.
    QVERIFY(window_->isWindowModified());
    QVERIFY(window_->windowTitle().contains(QLatin1Char('*')));
}

void TestMainWindow::tabIndentsLines() {
    editor()->setPlainText(QStringLiteral("первый\nвторой"));
    // Tab сдвигает текст вправо вместо того, чтобы покинуть редактор.
    pressKey(editor(), Qt::Key_Tab);
    QCOMPARE(editor()->toPlainText(), QStringLiteral("    первый\nвторой"));

    // Сдвигаются все строки, которых касается выделение.
    editor()->selectAll();
    pressKey(editor(), Qt::Key_Tab);
    QCOMPARE(editor()->toPlainText(), QStringLiteral("        первый\n    второй"));
}

void TestMainWindow::backtabRemovesIndentation() {
    editor()->setPlainText(QStringLiteral("  две строки"));
    editor()->moveCursor(QTextCursor::Start);
    pressKey(editor(), Qt::Key_Backtab);
    // Уходит только отступ. Текст остаётся как есть.
    QCOMPARE(editor()->toPlainText(), QStringLiteral("две строки"));
}

void TestMainWindow::cursorPositionIsShown() {
    editor()->setPlainText(QStringLiteral("абв\nгде"));
    QCOMPARE(positionText(), QStringLiteral("Строка 1, столбец 1"));
    editor()->moveCursor(QTextCursor::End);
    QCOMPARE(positionText(), QStringLiteral("Строка 2, столбец 4"));
}

void TestMainWindow::saveAsksForFileAndWritesIt() {
    const QString text = QStringLiteral("# Заголовок\n\nТекст документа.");
    editor()->setPlainText(text);
    const QString path = fileName(QStringLiteral("заметка.md"));

    dialogs_->expectFile(path);
    action(QStringLiteral("actionSave"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    QCOMPARE(readBytes(path), text);
    QCOMPARE(window_->filePath(), path);
    // Документ сохранён: у него больше нет несохранённых изменений, и его
    // имя находится в заголовке.
    QVERIFY(!window_->isWindowModified());
    QVERIFY(window_->windowTitle().contains(QStringLiteral("заметка.md")));
}

void TestMainWindow::saveAddsExtension() {
    editor()->setPlainText(QStringLiteral("текст"));
    // Имя записывается без расширения.
    dialogs_->expectFile(fileName(QStringLiteral("имя")));
    action(QStringLiteral("actionSave"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    QVERIFY(QFileInfo::exists(fileName(QStringLiteral("имя.md"))));
    QVERIFY(window_->filePath().endsWith(QStringLiteral(".md")));
}

void TestMainWindow::saveAgainNeedsNoDialog() {
    const QString path = fileName(QStringLiteral("заметка.md"));
    editor()->setPlainText(QStringLiteral("первая"));
    dialogs_->expectFile(path);
    action(QStringLiteral("actionSave"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    // У документа уже есть файл: следующее сохранение пишет в него, не спрашивая.
    editor()->setPlainText(QStringLiteral("вторая"));
    action(QStringLiteral("actionSave"))->trigger();
    QTest::qWait(100);
    QCOMPARE(readBytes(path), QStringLiteral("вторая"));
    QVERIFY(!window_->isWindowModified());
}

void TestMainWindow::saveAsWritesAnotherFile() {
    const QString first = fileName(QStringLiteral("первый.md"));
    const QString second = fileName(QStringLiteral("второй.md"));
    editor()->setPlainText(QStringLiteral("первая"));
    dialogs_->expectFile(first);
    action(QStringLiteral("actionSave"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    editor()->setPlainText(QStringLiteral("вторая"));
    dialogs_->expectFile(second);
    action(QStringLiteral("actionSaveAs"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    // Теперь документ идёт в новый файл. Старый остаётся как был.
    QCOMPARE(readBytes(second), QStringLiteral("вторая"));
    QCOMPARE(readBytes(first), QStringLiteral("первая"));
    QCOMPARE(window_->filePath(), second);
    QVERIFY(window_->windowTitle().contains(QStringLiteral("второй.md")));
}

void TestMainWindow::cancelledSaveChangesNothing() {
    typeText(QStringLiteral("текст"));
    dialogs_->expectCancel();
    action(QStringLiteral("actionSave"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    QVERIFY(window_->filePath().isEmpty());
    QVERIFY(window_->isWindowModified());
    QVERIFY(QDir(directory_->path()).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty());
}

void TestMainWindow::failedSaveIsReported() {
    typeText(QStringLiteral("текст"));
    // Файл нельзя записать туда, где нет каталога.
    dialogs_->expectFile(fileName(QStringLiteral("нет-каталога/заметка.md")));
    dialogs_->expectMessage(QMessageBox::Ok);
    action(QStringLiteral("actionSave"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    // Документ не сохранён, и его текст всё ещё на месте.
    QVERIFY(window_->filePath().isEmpty());
    QVERIFY(window_->isWindowModified());
    QCOMPARE(editor()->toPlainText(), QStringLiteral("текст"));
}

void TestMainWindow::openReadsFile() {
    const QString path = fileName(QStringLiteral("из файла.md"));
    DocumentIO::saveMarkdown(path, QStringLiteral("# Из файла\n\nтекст файла"));

    dialogs_->expectFile(path);
    action(QStringLiteral("actionOpen"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    // Текст находится в редакторе, а предпросмотр показывает, что он означает.
    QCOMPARE(editor()->toPlainText(), QStringLiteral("# Из файла\n\nтекст файла"));
    QTRY_VERIFY(showsBlock(QStringLiteral("Из файла")));
    QCOMPARE(formatOfText(*preview()->document(), QStringLiteral("Из файла")).fontWeight(),
             int(QFont::Bold));
    QVERIFY(!window_->isWindowModified());
    QVERIFY(window_->windowTitle().contains(QStringLiteral("из файла.md")));
}

void TestMainWindow::openOfMissingFileIsReported() {
    editor()->setPlainText(QStringLiteral("прежний текст"));
    dialogs_->expectMessage(QMessageBox::Ok);
    // Так открывается файл из командной строки.
    window_->openFile(fileName(QStringLiteral("нет-файла.md")));
    QTRY_VERIFY(dialogs_->isDone());

    // То, что было в редакторе, остаётся там.
    QCOMPARE(editor()->toPlainText(), QStringLiteral("прежний текст"));
}

void TestMainWindow::newDocumentAsksAboutUnsavedChanges() {
    typeText(QStringLiteral("изменённый текст"));

    // Пользователь передумывает: документ остаётся.
    dialogs_->expectMessage(QMessageBox::Cancel);
    action(QStringLiteral("actionNew"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());
    QCOMPARE(editor()->toPlainText(), QStringLiteral("изменённый текст"));

    // Пользователь отбрасывает изменения: приходит новый пустой документ.
    dialogs_->expectMessage(QMessageBox::Discard);
    action(QStringLiteral("actionNew"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());
    QVERIFY(editor()->toPlainText().isEmpty());
    QVERIFY(!window_->isWindowModified());
    // [*] в заголовке — место метки документа, который не сохранён.
    QVERIFY(window_->windowTitle().remove(QStringLiteral("[*]")) ==
            QStringLiteral("Безымянный документ.md — mdeditor"));
}

void TestMainWindow::closeAsksAboutUnsavedChanges() {
    const QString text = QStringLiteral("несохранённый текст");
    const QString path = fileName(QStringLiteral("при закрытии.md"));
    typeText(text);

    // Пользователь отменяет: окно остаётся открытым.
    dialogs_->expectMessage(QMessageBox::Cancel);
    QVERIFY(!window_->close());
    QVERIFY(window_->isVisible());

    // Пользователь сохраняет: файл записан, и окно закрывается.
    dialogs_->expectMessage(QMessageBox::Save);
    dialogs_->expectFile(path);
    QVERIFY(window_->close());
    QVERIFY(!window_->isVisible());
    QCOMPARE(readBytes(path), text);
}

void TestMainWindow::exportHtmlWritesPage() {
    typeText(QStringLiteral("# Титул\n\nТекст **жирный**."));
    const QString path = fileName(QStringLiteral("страница.html"));
    dialogs_->expectFile(path);
    action(QStringLiteral("actionExportHtml"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    const QString html = readBytes(path);
    QVERIFY(html.startsWith(QStringLiteral("<!DOCTYPE html>")));
    QVERIFY(html.contains(QStringLiteral("<title>Титул</title>")));
    QVERIFY(html.contains(QStringLiteral("<h1>Титул</h1>")));
    QVERIFY(html.contains(QStringLiteral("<strong>жирный</strong>")));
    // Экспорт не является сохранением документа.
    QVERIFY(window_->isWindowModified());
}

void TestMainWindow::exportPdfWritesFile() {
    editor()->setPlainText(QStringLiteral("# Титул\n\nТекст."));
    const QString path = fileName(QStringLiteral("документ.pdf"));
    dialogs_->expectFile(path);
    action(QStringLiteral("actionExportPdf"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.read(5).startsWith("%PDF-"));
}

void TestMainWindow::cancelledExportWritesNothing() {
    typeText(QStringLiteral("текст"));
    dialogs_->expectCancel();
    action(QStringLiteral("actionExportPdf"))->trigger();
    QTRY_VERIFY(dialogs_->isDone());

    QVERIFY(QDir(directory_->path()).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty());
}

void TestMainWindow::previewOpensLinks() {
    // Документ со ссылкой на файл рядом с ним и ссылкой в сеть.
    const QString document = fileName(QStringLiteral("документ.md"));
    DocumentIO::saveMarkdown(
        document, QStringLiteral("[файл](соседний.txt)\n\n[сайт](https://example.com/страница)\n\n"
                                 "[пропажа](нет-файла.txt)"));
    DocumentIO::saveMarkdown(fileName(QStringLiteral("соседний.txt")),
                             QStringLiteral("сосед"));

    UrlReceiver receiver;
    QDesktopServices::setUrlHandler(QStringLiteral("file"), &receiver, "openUrl");
    QDesktopServices::setUrlHandler(QStringLiteral("https"), &receiver, "openUrl");
    dialogs_->expectMessage(QMessageBox::Ok);
    window_->openFile(document);

    // Панель просит систему открыть адрес так же, как она делает это для
    // щелчка по ссылке.
    const auto click = [this](const QString& link) {
        QMetaObject::invokeMethod(preview(), "anchorClicked", Q_ARG(QUrl, QUrl(link)));
    };
    click(QStringLiteral("соседний.txt"));
    QTRY_COMPARE(receiver.opened.size(), 1);
    QCOMPARE(receiver.opened.last(),
             QUrl::fromLocalFile(fileName(QStringLiteral("соседний.txt"))));

    click(QStringLiteral("https://example.com/страница"));
    QTRY_COMPARE(receiver.opened.size(), 2);
    QCOMPARE(receiver.opened.last(), QUrl(QStringLiteral("https://example.com/страница")));

    // Ссылка на файл, которого нет, о которой сообщается вместо открытия.
    click(QStringLiteral("нет-файла.txt"));
    QTRY_VERIFY(dialogs_->isDone());
    QTest::qWait(50);
    QCOMPARE(receiver.opened.size(), 2);

    QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
    QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
}

int main(int argc, char* argv[]) {
    // Используются диалоги Qt: диалоги оконной системы нельзя ответить из теста.
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication application(argc, argv);
    TestMainWindow test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_main_window.moc"
