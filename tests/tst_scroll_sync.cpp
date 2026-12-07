#include "gui/main_window.h"
#include "gui/markdown_editor.h"
#include "gui/markdown_preview.h"

#include <QApplication>
#include <QScrollBar>
#include <QTemporaryDir>

#include <QtTest>

#include <cmath>
#include <memory>

using mdeditor::MainWindow;

namespace {

// Длинный документ из однородных абзацев: две строки текста и одна пустая
// на абзац. Однородность делает соответствие панелей предсказуемым.
QString longDocument(int paragraphs) {
    QString document;
    for (int index = 0; index < paragraphs; ++index) {
        document += QStringLiteral("Абзац %1, строка первая.\n").arg(index + 1);
        document += QStringLiteral("Абзац %1, строка вторая.\n\n").arg(index + 1);
    }
    return document;
}

}  // namespace

// Синхронизация прокрутки панелей: то, что стоит посередине одной панели,
// встаёт посередине другой.
class TestScrollSync : public QObject {
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void editorScrollMovesPreview();
    void previewScrollMovesEditor();
    void centerOnSourceLinePutsLineInMiddle();

private:
    std::unique_ptr<QTemporaryDir> directory_;
    MainWindow* window_ = nullptr;
};

void TestScrollSync::init() {
    directory_ = std::make_unique<QTemporaryDir>();
    QVERIFY(directory_->isValid());
    window_ = new MainWindow;
    window_->show();
    QVERIFY(QTest::qWaitForWindowExposed(window_));
    window_->editor()->setPlainText(longDocument(300));
    // Предпросмотр строится после короткой паузы набора.
    QTRY_VERIFY(!window_->preview()->document()->isEmpty());
}

void TestScrollSync::cleanup() {
    delete window_;
    directory_.reset();
}

void TestScrollSync::editorScrollMovesPreview() {
    auto* editorBar = window_->editor()->verticalScrollBar();
    auto* previewBar = window_->preview()->verticalScrollBar();
    QTRY_VERIFY(previewBar->maximum() > 0);

    // Прокрутка редактора без обращений к предпросмотру: панель должна
    // последовать сама.
    editorBar->setValue(editorBar->maximum() / 2);
    const double editorLine = window_->editor()->sourceLineAtViewportMiddle();
    const double previewLine = window_->preview()->sourceLineAtViewportMiddle();
    QVERIFY(previewBar->value() > 0);
    QVERIFY(std::abs(editorLine - previewLine) < 3.0);

    // И в другой конец документа.
    editorBar->setValue(editorBar->maximum() / 7);
    const double editorTop = window_->editor()->sourceLineAtViewportMiddle();
    const double previewTop = window_->preview()->sourceLineAtViewportMiddle();
    QVERIFY(std::abs(editorTop - previewTop) < 3.0);
}

void TestScrollSync::previewScrollMovesEditor() {
    auto* editorBar = window_->editor()->verticalScrollBar();
    auto* previewBar = window_->preview()->verticalScrollBar();
    QTRY_VERIFY(previewBar->maximum() > 0);

    // Прокрутка предпросмотра без обращений к редактору.
    previewBar->setValue(previewBar->maximum() / 2);
    const double editorLine = window_->editor()->sourceLineAtViewportMiddle();
    const double previewLine = window_->preview()->sourceLineAtViewportMiddle();
    QVERIFY(editorBar->value() > 0);
    QVERIFY(std::abs(editorLine - previewLine) < 3.0);

    // И в другой конец документа.
    previewBar->setValue(previewBar->maximum() / 7);
    const double editorTop = window_->editor()->sourceLineAtViewportMiddle();
    const double previewTop = window_->preview()->sourceLineAtViewportMiddle();
    QVERIFY(std::abs(editorTop - previewTop) < 3.0);
}

void TestScrollSync::centerOnSourceLinePutsLineInMiddle() {
    // Строка посередине редактора.
    window_->editor()->centerOnSourceLine(450.0);
    QVERIFY(std::abs(window_->editor()->sourceLineAtViewportMiddle() - 450.0) < 1.0);
    // Предпросмотр выравнивается по ней сам.
    QVERIFY(std::abs(window_->preview()->sourceLineAtViewportMiddle() - 450.0) < 3.0);

    // И предпросмотр умеет встать на строку сам. Строка не у края
    // документа: у края позицию ограничивает конец прокрутки.
    window_->preview()->centerOnSourceLine(600.0);
    QVERIFY(std::abs(window_->preview()->sourceLineAtViewportMiddle() - 600.0) < 1.0);
    QVERIFY(std::abs(window_->editor()->sourceLineAtViewportMiddle() - 600.0) < 3.0);
}

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    TestScrollSync test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_scroll_sync.moc"
