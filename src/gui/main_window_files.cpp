#include "main_window.h"

#include "markdown_editor.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QStatusBar>
#include <QTextDocument>
#include <QTimer>

#include "core/document_io.h"

namespace mdeditor {
namespace {

// Как долго сообщения о файлах остаются в строке состояния.
constexpr int kMessageMs = 6000;

QString untitledName() { return QStringLiteral("Безымянный документ.md"); }

// Имя документа без каталога и без расширения.
QString documentName(const QString& filePath) {
    return filePath.isEmpty() ? QStringLiteral("Безымянный документ")
                              : QFileInfo(filePath).completeBaseName();
}

}  // namespace

QString MainWindow::markdownFilters() {
    return QStringLiteral("Документы Markdown (*.md *.markdown);;Текстовые файлы (*.txt);;"
                          "Все файлы (*)");
}

void MainWindow::openFile(const QString& path) { loadFile(path); }

void MainWindow::loadFile(const QString& path) {
    try {
        loadText(DocumentIO::loadMarkdown(path), path);
    } catch (const std::exception& error) {
        showFileError(error);
    }
}

void MainWindow::loadText(const QString& text, const QString& path) {
    filePath_ = path;
    if (!path.isEmpty()) lastDirectory_ = QFileInfo(path).absolutePath();
    editor_->setPlainText(text);
    // Новый текст не является изменением документа. Окну об этом сообщается
    // явно: движок очищает свою собственную метку изменённого документа,
    // ничего об этом не сообщая.
    editor_->document()->setModified(false);
    setWindowModified(false);
    // Предпросмотр показывает новый текст сразу, вместо ожидания паузы.
    previewTimer_->stop();
    updatePreview();
    updateWindowTitle();
    if (!path.isEmpty()) {
        statusBar()->showMessage(
            QStringLiteral("Открыт: %1").arg(QDir::toNativeSeparators(path)), kMessageMs);
    }
}

bool MainWindow::maybeSave() {
    if (!editor_->document()->isModified()) return true;
    const auto answer = QMessageBox::warning(
        this, QStringLiteral("Несохранённые изменения"),
        QStringLiteral("Документ изменён. Сохранить изменения?"), QMessageBox::Save |
                                                                      QMessageBox::Discard |
                                                                      QMessageBox::Cancel,
        QMessageBox::Save);
    if (answer == QMessageBox::Cancel) return false;
    // Пользователь продолжает, только когда документ сохранён или его
    // изменения отброшены.
    return answer == QMessageBox::Discard || saveDocument() == SaveResult::Saved;
}

MainWindow::SaveResult MainWindow::saveDocument() {
    if (filePath_.isEmpty()) return saveDocumentAs() ? SaveResult::Saved : SaveResult::Cancelled;
    return saveTo(filePath_) ? SaveResult::Saved : SaveResult::NotSaved;
}

bool MainWindow::saveDocumentAs() {
    const QString suggested =
        filePath_.isEmpty() ? QDir(dialogDirectory()).filePath(untitledName()) : filePath_;
    const QString path = askWritePath(QStringLiteral("Сохранить документ"), markdownFilters(),
                                      QStringLiteral(".md"), suggested);
    return !path.isEmpty() && saveTo(path);
}

bool MainWindow::saveTo(const QString& path) {
    try {
        DocumentIO::saveMarkdown(path, editor_->toPlainText());
    } catch (const std::exception& error) {
        showFileError(error);
        return false;
    }
    filePath_ = path;
    lastDirectory_ = QFileInfo(path).absolutePath();
    editor_->document()->setModified(false);
    setWindowModified(false);
    updateWindowTitle();
    statusBar()->showMessage(
        QStringLiteral("Сохранено: %1").arg(QDir::toNativeSeparators(path)), kMessageMs);
    return true;
}

void MainWindow::exportHtml() {
    const QString suggested =
        QDir(dialogDirectory()).filePath(documentName(filePath_) + QStringLiteral(".html"));
    const QString path = askWritePath(QStringLiteral("Экспорт в HTML"),
                                      QStringLiteral("Документ HTML (*.html *.htm)"),
                                      QStringLiteral(".html"), suggested);
    if (path.isEmpty()) return;
    try {
        DocumentIO::exportHtml(path, editor_->toPlainText(), sourceDirectory());
    } catch (const std::exception& error) {
        showFileError(error);
        return;
    }
    statusBar()->showMessage(
        QStringLiteral("Экспортировано в HTML: %1").arg(QDir::toNativeSeparators(path)), kMessageMs);
}

void MainWindow::exportPdf() {
    const QString suggested =
        QDir(dialogDirectory()).filePath(documentName(filePath_) + QStringLiteral(".pdf"));
    const QString path =
        askWritePath(QStringLiteral("Экспорт в PDF"), QStringLiteral("Документ PDF (*.pdf)"),
                     QStringLiteral(".pdf"), suggested);
    if (path.isEmpty()) return;
    try {
        DocumentIO::exportPdf(path, editor_->toPlainText(), sourceDirectory());
    } catch (const std::exception& error) {
        showFileError(error);
        return;
    }
    statusBar()->showMessage(
        QStringLiteral("Экспортировано в PDF: %1").arg(QDir::toNativeSeparators(path)), kMessageMs);
}

QString MainWindow::sourceDirectory() const {
    return filePath_.isEmpty() ? QString() : QFileInfo(filePath_).absolutePath();
}

QString MainWindow::dialogDirectory() const {
    return lastDirectory_.isEmpty() ? QDir::homePath() : lastDirectory_;
}

QString MainWindow::askWritePath(const QString& title, const QString& filters,
                                 const QString& extension, const QString& suggestedName) {
    QString path = QFileDialog::getSaveFileName(this, title, suggestedName, filters);
    // Имя без расширения получает расширение формата.
    if (!path.isEmpty() && QFileInfo(path).suffix().isEmpty()) path += extension;
    return path;
}

}  // namespace mdeditor
