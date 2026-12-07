#pragma once

#include <QString>

#include <memory>

#include "core/rich_text_document.h"

class QTextDocument;

namespace mdeditor {

// Файлы редактора и документы, которые создаются из текста Markdown.
// Функции выбрасывают std::runtime_error с сообщением, которое можно
// показать пользователю, когда что-то идёт не так.
class DocumentIO {
public:
    // Читает текстовый файл как UTF-8. Файл не в UTF-8 читается в системной
    // кодировке. Разрывы строк всех видов становятся LF.
    static QString loadMarkdown(const QString& path);

    // Записывает текст в файл в UTF-8. Файл сохраняет своё старое содержимое,
    // когда запись не удалась.
    static void saveMarkdown(const QString& path, const QString& markdown);

    // Документ предпросмотра. Им никто не владеет: владельцем становится
    // вызывающий. Пути изображений отсчитываются от sourceDirectory.
    // Когда lineMap не равен nullptr, в него записывается соответствие
    // блоков документа строкам исходника.
    static std::unique_ptr<QTextDocument> createPreviewDocument(const QString& markdown,
                                                                 const QString& sourceDirectory,
                                                                 const TextStyle& style,
                                                                 ImageCache* images,
                                                                 SourceLineMap* lineMap = nullptr);

    // Автономная HTML-страница с отрендеренным Markdown. Пути изображений
    // становятся относительными к outputDirectory, когда он отличается от
    // sourceDirectory, каталога файла Markdown: они продолжают работать там,
    // куда сохранена страница. Заголовок становится заголовком страницы,
    // когда в документе нет заголовка первого уровня.
    static QString renderHtml(const QString& markdown, const QString& sourceDirectory = QString(),
                              const QString& outputDirectory = QString(),
                              const QString& title = QString());

    static void exportHtml(const QString& path, const QString& markdown,
                           const QString& sourceDirectory = QString());

    // Записывает отрендеренный Markdown в файл PDF со страницами формата A4.
    static void exportPdf(const QString& path, const QString& markdown,
                          const QString& sourceDirectory = QString(), ImageCache* images = nullptr);
};

}  // namespace mdeditor
