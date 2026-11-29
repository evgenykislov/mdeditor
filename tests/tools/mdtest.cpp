#include "core/markdown_renderer.h"

#include <QFile>
#include <QTextStream>

// Инструмент разработки: читает Markdown со стандартного ввода и печатает
// фрагмент HTML и заголовок, которые конвертер делает из него.
int main() {
    QTextStream input(stdin, QIODevice::ReadOnly);
    input.setCodec("UTF-8");
    const QString markdown = input.readAll();
    QTextStream out(stdout, QIODevice::WriteOnly);
    out.setCodec("UTF-8");
    out << mdeditor::markdownToHtml(markdown) << "\n";
    out << "TITLE: " << mdeditor::documentTitle(markdown, "<запасной>") << "\n";
    return 0;
}
