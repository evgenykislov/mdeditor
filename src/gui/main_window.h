#pragma once

#include <QMainWindow>
#include <QString>

#include <exception>

class QLabel;
class QCloseEvent;
class QSplitter;
class QTimer;

namespace mdeditor {

class MarkdownEditor;
class MarkdownPreview;

// Окно программы: редактор текста Markdown слева и документ, который из него
// получается, справа.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Читает файл Markdown в редактор. Причина показывается в сообщении,
    // когда файл не удаётся прочитать.
    void openFile(const QString& path);

    MarkdownEditor* editor() const { return editor_; }
    MarkdownPreview* preview() const { return preview_; }
    // Файл документа. Он пуст, пока документ не сохранён.
    QString filePath() const { return filePath_; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    // Чем закончилось сохранение документа.
    enum class SaveResult { Saved, NotSaved, Cancelled };

    // Файлы, которые показывает диалог открытия.
    static QString markdownFilters();

    void createActions();
    void loadText(const QString& text, const QString& path);

    // Показывает текст редактора в предпросмотре.
    void updatePreview();
    void updateWindowTitle();
    void updateCursorPosition();
    void showFileError(const std::exception& error);

    // Ставит то, что стоит посередине одной панели, посередине другой.
    void syncPreviewToEditor();
    void syncEditorToPreview();

    // Спрашивает, следует ли сохранить изменения документа. Возвращает
    // false, когда пользователь решил не продолжать то, что собиралось
    // произойти.
    bool maybeSave();
    SaveResult saveDocument();
    // Возвращает false, когда пользователь отменил диалог или файл не
    // удалось записать.
    bool saveDocumentAs();
    bool saveTo(const QString& path);
    void loadFile(const QString& path);
    void exportHtml();
    void exportPdf();

    // Каталог, от которого отсчитываются относительные пути изображений.
    QString sourceDirectory() const;
    // Каталог, который показывают файловые диалоги: тот, что использовался последним.
    QString dialogDirectory() const;
    // Спрашивает файл для записи. Расширение добавляется к имени, у которого
    // его нет. Возвращает пустую строку, когда пользователь отменяет диалог.
    QString askWritePath(const QString& title, const QString& filters,
                         const QString& extension, const QString& suggestedName);

    MarkdownEditor* editor_;
    MarkdownPreview* preview_;
    QSplitter* splitter_;
    QLabel* positionLabel_;
    // Отсчитывает время от последнего изменения текста до следующего предпросмотра.
    QTimer* previewTimer_;
    QString filePath_;
    QString lastDirectory_;
    // Панели синхронизируются в этот момент: их взаимные вызовы не идут
    // по кругу.
    bool syncingPanels_ = false;
};

}  // namespace mdeditor
