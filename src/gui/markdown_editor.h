#pragma once

#include <QPlainTextEdit>

class QKeyEvent;

namespace mdeditor {

// Панель, в которой редактируется текст Markdown.
class MarkdownEditor : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit MarkdownEditor(QWidget* parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    // Добавляет колонки пробелов к началу строк, которых касается выделение.
    // Отступ строк укорачивается на это число колонок, когда число
    // отрицательное.
    void indentBy(int columns);

    // Строка, в которой стоит курсор, получает свой собственный цвет.
    void highlightCurrentLine();
};

}  // namespace mdeditor
