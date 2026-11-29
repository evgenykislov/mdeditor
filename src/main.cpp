#include <QApplication>
#include <QCoreApplication>
#include <QFileInfo>
#include <QStringList>

#include "gui/main_window.h"

int main(int argc, char* argv[]) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Окно выглядит одинаково на экранах с высокой плотностью пикселей.
    // Qt 6 делает это сам.
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    // Имена говорят настройкам программы, к чему они относятся.
    QCoreApplication::setOrganizationName(QStringLiteral("mdeditor"));
    QCoreApplication::setApplicationName(QStringLiteral("mdeditor"));
    QCoreApplication::setApplicationVersion(QStringLiteral(MDEDITOR_VERSION));

    QApplication application(argc, argv);

    mdeditor::MainWindow window;
    // Файл, названный в командной строке, открывается: программу можно
    // назначить редактором файлов Markdown в системе.
    const QStringList arguments = QCoreApplication::arguments();
    if (arguments.size() > 1) window.openFile(QFileInfo(arguments.at(1)).absoluteFilePath());
    window.show();
    return application.exec();
}
