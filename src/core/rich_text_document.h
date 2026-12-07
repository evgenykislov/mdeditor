#pragma once

#include <QHash>
#include <QImage>
#include <QString>

#include <memory>
#include <utility>
#include <vector>

class QPaintDevice;
class QTextDocument;

namespace mdeditor {

// Соответствие блоков документа предпросмотра строкам исходного текста
// Markdown. Записи идут в порядке документа и упорядочены по обоим числам:
// (номер блока, первая строка исходника этого блока).
using SourceLineMap = std::vector<std::pair<int, int>>;

// Шрифты документа, которые показывает и печатает движок форматированного
// текста Qt.
struct TextStyle {
    QString fontFamily;
    QString codeFontFamily;
    // В пунктах.
    double fontSize = 11.0;
};

// Шрифты системы: шрифт её интерфейса для текста и моноширинный шрифт
// системы для кода.
TextStyle defaultTextStyle();

// Изображения документов по пути файла. Нулевое изображение означает файл,
// который не удалось загрузить: к диску за ним больше не обращаются.
class ImageCache {
public:
    QImage image(const QString& path);
    void clear();

private:
    QHash<QString, QImage> images_;
};

// Документ, который показывает текст Markdown в движке форматированного
// текста Qt. Изображения загружаются через кэш: относительный путь ищется
// в sourceDirectory. Документом никто не владеет: владельцем становится
// вызывающий.
//
// Когда lineMap не равен nullptr, документ строится с метками начала
// блоков, которые спариваются со строками исходника и убираются из текста;
// в карту записывается то, что получилось. Карта нужна синхронизации
// прокрутки панелей.
std::unique_ptr<QTextDocument> createRichTextDocument(const QString& markdown,
                                                       const QString& sourceDirectory,
                                                       const TextStyle& style,
                                                       ImageCache* images,
                                                       SourceLineMap* lineMap = nullptr);

// Сжимает изображения, которые шире width, так, чтобы они в неё помещались.
// Остальные изображения показываются в их естественном размере. Ширина
// указана в единицах устройства, которое будет рисовать документ: у страницы
// PDF их гораздо больше, чем у экрана на том же месте. Без устройства
// ширина указана в пикселях экрана.
void fitImagesToWidth(QTextDocument& document, qreal width, QPaintDevice* device = nullptr);

}  // namespace mdeditor
