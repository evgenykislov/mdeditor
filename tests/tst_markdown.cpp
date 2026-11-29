#include "core/markdown_renderer.h"

#include <QtTest>

using mdeditor::documentTitle;
using mdeditor::markdownToHtml;
using mdeditor::MarkdownRenderOptions;
using mdeditor::RenderTarget;

// Конвертер Markdown.
class TestMarkdown : public QObject {
    Q_OBJECT

private slots:
    // Во что превращается текст Markdown.
    void html_data();
    void html();

    // Примеры спецификаций CommonMark и GitHub Flavored Markdown.
    void specExamples_data();
    void specExamples();

    // Различия, которые нужны предпросмотру и экспорту в PDF.
    void richText_data();
    void richText();

    void title_data();
    void title();

    void emptyText();
    void plainTextOfLink();
    // Ничто не заставляет конвертер зависнуть или упасть.
    void hostileText_data();
    void hostileText();
};

void TestMarkdown::html_data() {
    QTest::addColumn<QString>("markdown");
    QTest::addColumn<QString>("html");

    QTest::newRow("заголовок первого уровня")
        << QStringLiteral("# Заголовок") << QStringLiteral("<h1>Заголовок</h1>");
    QTest::newRow("заголовок с закрывающими знаками")
        << QStringLiteral("## Второй ##") << QStringLiteral("<h2>Второй</h2>");
    QTest::newRow("заголовок шестого уровня")
        << QStringLiteral("###### Шестой") << QStringLiteral("<h6>Шестой</h6>");
    QTest::newRow("семь знаков не являются заголовком")
        << QStringLiteral("####### Семь решёток")
        << QStringLiteral("<p>####### Семь решёток</p>");
    QTest::newRow("знак без пробела не является заголовком")
        << QStringLiteral("#Решётка") << QStringLiteral("<p>#Решётка</p>");
    QTest::newRow("заголовок setext первого уровня")
        << QStringLiteral("Заголовок\n===") << QStringLiteral("<h1>Заголовок</h1>");
    QTest::newRow("заголовок setext второго уровня")
        << QStringLiteral("Подзаголовок\n---") << QStringLiteral("<h2>Подзаголовок</h2>");

    QTest::newRow("один абзац из двух строк")
        << QStringLiteral("Первая строка\nвторая строка")
        << QStringLiteral("<p>Первая строка\nвторая строка</p>");
    QTest::newRow("два абзаца")
        << QStringLiteral("Первая.\n\nВторая.") << QStringLiteral("<p>Первая.</p>\n<p>Вторая.</p>");

    QTest::newRow("курсив и жирный")
        << QStringLiteral("*курсив* **жирный** ***оба***")
        << QStringLiteral("<p><em>курсив</em> <strong>жирный</strong> "
                          "<em><strong>оба</strong></em></p>");
    QTest::newRow("выделение подчёркиваниями")
        << QStringLiteral("_курсив_ __жирный__")
        << QStringLiteral("<p><em>курсив</em> <strong>жирный</strong></p>");
    QTest::newRow("выделение внутри слова")
        << QStringLiteral("под**черк**нутый")
        << QStringLiteral("<p>под<strong>черк</strong>нутый</p>");
    QTest::newRow("звёздочки с пробелами вокруг не являются знаками выделения")
        << QStringLiteral("5 * 3 = 15, 2 * 2 = 4")
        << QStringLiteral("<p>5 * 3 = 15, 2 * 2 = 4</p>");

    QTest::newRow("фрагмент кода сохраняет HTML как текст")
        << QStringLiteral("`<тег>`") << QStringLiteral("<p><code>&lt;тег&gt;</code></p>");
    QTest::newRow("фрагмент кода с обратными кавычками внутри")
        << QStringLiteral("`` `код` ``") << QStringLiteral("<p><code>`код`</code></p>");
    QTest::newRow("фрагмент кода без закрывающего знака")
        << QStringLiteral("`нет пары") << QStringLiteral("<p>`нет пары</p>");
    QTest::newRow("блок кода с языком")
        << QStringLiteral("```cpp\nint x;\n```")
        << QStringLiteral("<pre><code class=\"language-cpp\">int x;\n</code></pre>");
    QTest::newRow("блок кода сохраняет HTML как текст")
        << QStringLiteral("```\n<b>не жирный</b>\n```")
        << QStringLiteral("<pre><code>&lt;b&gt;не жирный&lt;/b&gt;\n</code></pre>");
    QTest::newRow("блок кода в тильдах с пустыми строками")
        << QStringLiteral("~~~\nпервая\n\nвторая\n~~~")
        << QStringLiteral("<pre><code>первая\n\nвторая\n</code></pre>");
    QTest::newRow("блок кода с отступом")
        << QStringLiteral("    отступ") << QStringLiteral("<pre><code>отступ\n</code></pre>");
    QTest::newRow("ничто из текста не разбирается внутри блока кода")
        << QStringLiteral("```\n# не заголовок\n*не курсив*\n```")
        << QStringLiteral("<pre><code># не заголовок\n*не курсив*\n</code></pre>");

    QTest::newRow("список с маркерами")
        << QStringLiteral("- один\n- два") << QStringLiteral("<ul>\n<li>один</li>\n<li>два</li>\n</ul>");
    QTest::newRow("упорядоченный список")
        << QStringLiteral("1. один\n2. два")
        << QStringLiteral("<ol>\n<li>один</li>\n<li>два</li>\n</ol>");
    QTest::newRow("упорядоченный список не начинается с единицы")
        << QStringLiteral("3. три") << QStringLiteral("<ol start=\"3\">\n<li>три</li>\n</ol>");
    QTest::newRow("вложенный список")
        << QStringLiteral("- один\n  - вложенный\n- два")
        << QStringLiteral("<ul>\n<li>один\n<ul>\n<li>вложенный</li>\n</ul>\n</li>\n<li>два</li>\n</ul>");
    QTest::newRow("свободный список имеет абзацы")
        << QStringLiteral("- один\n\n- два")
        << QStringLiteral("<ul>\n<li>\n<p>один</p>\n</li>\n<li>\n<p>два</p>\n</li>\n</ul>");
    QTest::newRow("строка текста продолжает последний элемент списка")
        << QStringLiteral("1. один\n2. два\nне пункт")
        << QStringLiteral("<ol>\n<li>один</li>\n<li>два\nне пункт</li>\n</ol>");
    QTest::newRow("список задач")
        << QStringLiteral("- [ ] купить хлеб\n- [x] сделать дело")
        << QStringLiteral("<ul>\n<li><input disabled=\"\" type=\"checkbox\"> купить хлеб</li>\n"
                          "<li><input checked=\"\" disabled=\"\" type=\"checkbox\"> сделать дело</li>\n</ul>");
    QTest::newRow("зачёркивание")
        << QStringLiteral("~~удалено~~") << QStringLiteral("<p><del>удалено</del></p>");

    QTest::newRow("цитата")
        << QStringLiteral("> цитата") << QStringLiteral("<blockquote>\n<p>цитата</p>\n</blockquote>");
    QTest::newRow("цитата внутри цитаты")
        << QStringLiteral("> внешняя\n> > внутренняя")
        << QStringLiteral("<blockquote>\n<p>внешняя</p>\n<blockquote>\n<p>внутренняя</p>\n"
                          "</blockquote>\n</blockquote>");
    QTest::newRow("тематический разрыв") << QStringLiteral("---") << QStringLiteral("<hr>");
    QTest::newRow("тематический разрыв из звёздочек")
        << QStringLiteral("* * *") << QStringLiteral("<hr>");

    QTest::newRow("ссылка с заголовком")
        << QStringLiteral("[текст](http://example.com/ \"Заголовок\")")
        << QStringLiteral("<p><a href=\"http://example.com/\" title=\"Заголовок\">текст</a></p>");
    QTest::newRow("адрес кодируется: пробел и буквы вне ASCII получают коды")
        << QStringLiteral("[текст](</путь с пробелом>)")
        << QStringLiteral("<p><a href=\"/%D0%BF%D1%83%D1%82%D1%8C%20%D1%81%20%D0%BF%D1%80%D0"
                          "%BE%D0%B1%D0%B5%D0%BB%D0%BE%D0%BC\">текст</a></p>");
    QTest::newRow("ссылка по метке")
        << QStringLiteral("[текст][куда]\n\n[куда]: http://example.com \"Заголовок\"")
        << QStringLiteral("<p><a href=\"http://example.com\" title=\"Заголовок\">текст</a></p>");
    QTest::newRow("короткая ссылка")
        << QStringLiteral("[текст]\n\n[текст]: /страница")
        << QStringLiteral("<p><a href=\"/%D1%81%D1%82%D1%80%D0%B0%D0%BD%D0%B8%D1%86%D0%B0\">текст</a></p>");
    QTest::newRow("ссылка без определения остаётся как есть")
        << QStringLiteral("[текст]") << QStringLiteral("<p>[текст]</p>");
    QTest::newRow("первое определение метки выигрывает")
        << QStringLiteral("[текст]\n\n[текст]: /первый\n[текст]: /второй")
        << QStringLiteral("<p><a href=\"/%D0%BF%D0%B5%D1%80%D0%B2%D1%8B%D0%B9\">текст</a></p>");
    QTest::newRow("определение внутри блока кода не является определением")
        << QStringLiteral("[текст]\n\n    [текст]: /внутри-кода")
        << QStringLiteral("<p>[текст]</p>\n<pre><code>[текст]: /внутри-кода\n</code></pre>");
    QTest::newRow("выделение внутри текста ссылки")
        << QStringLiteral("[*жирный* текст](/адрес)")
        << QStringLiteral("<p><a href=\"/%D0%B0%D0%B4%D1%80%D0%B5%D1%81\"><em>жирный</em> текст</a></p>");

    QTest::newRow("изображение с заголовком")
        << QStringLiteral("![описание](картина.png \"Название\")")
        << QStringLiteral("<p><img src=\"%D0%BA%D0%B0%D1%80%D1%82%D0%B8%D0%BD%D0%B0.png\" "
                          "alt=\"описание\" title=\"Название\"></p>");
    QTest::newRow("изображение по метке")
        << QStringLiteral("![описание][рисунок]\n\n[рисунок]: a.png")
        << QStringLiteral("<p><img src=\"a.png\" alt=\"описание\"></p>");
    QTest::newRow("альтернативный текст изображения без разметки")
        << QStringLiteral("![*жирный* `код`](a.png)")
        << QStringLiteral("<p><img src=\"a.png\" alt=\"жирный код\"></p>");

    QTest::newRow("автоссылка в угловых скобках")
        << QStringLiteral("<https://example.com>")
        << QStringLiteral("<p><a href=\"https://example.com\">https://example.com</a></p>");
    QTest::newRow("автоссылка на адрес почты")
        << QStringLiteral("<user@example.com>")
        << QStringLiteral("<p><a href=\"mailto:user@example.com\">user@example.com</a></p>");
    QTest::newRow("голый адрес становится ссылкой")
        << QStringLiteral("Сайт: https://example.com/страница.")
        << QStringLiteral("<p>Сайт: <a href=\"https://example.com/%D1%81%D1%82%D1%80%D0%B0%D0"
                          "%BD%D0%B8%D1%86%D0%B0\">https://example.com/страница</a>.</p>");
    QTest::newRow("голый адрес с www")
        << QStringLiteral("(www.example.org)")
        << QStringLiteral("<p>(<a href=\"http://www.example.org\">www.example.org</a>)</p>");
    QTest::newRow("голый адрес почты")
        << QStringLiteral("Пишите на user@example.com.")
        << QStringLiteral("<p>Пишите на <a href=\"mailto:user@example.com\">user@example.com</a>.</p>");

    QTest::newRow("именованные символьные ссылки")
        << QStringLiteral("&copy; 2024 &amp; &mdash;")
        << QStringLiteral("<p>© 2024 &amp; —</p>");
    QTest::newRow("ссылки из таблицы HTML5")
        << QStringLiteral("&HilbertSpace; &ngE;") << QStringLiteral("<p>\u210B \u2267\u0338</p>");
    QTest::newRow("числовые символьные ссылки")
        << QStringLiteral("&#169; &#x41;") << QStringLiteral("<p>© A</p>");
    QTest::newRow("ссылка без точки с запятой является текстом")
        << QStringLiteral("&copy") << QStringLiteral("<p>&amp;copy</p>");
    QTest::newRow("неизвестная ссылка является текстом")
        << QStringLiteral("&MadeUpEntity;") << QStringLiteral("<p>&amp;MadeUpEntity;</p>");

    QTest::newRow("экранирование обратной косой чертой")
        << QStringLiteral("\\*не курсив\\*") << QStringLiteral("<p>*не курсив*</p>");
    QTest::newRow("символы HTML экранируются в тексте")
        << QStringLiteral("a < b && c > d \"e\"")
        << QStringLiteral("<p>a &lt; b &amp;&amp; c &gt; d &quot;e&quot;</p>");
    QTest::newRow("сырой HTML проходит через")
        << QStringLiteral("<div class=\"x\">\n  <b>текст</b>\n</div>")
        << QStringLiteral("<div class=\"x\">\n  <b>текст</b>\n</div>");
    QTest::newRow("одинокая открывающая скобка является текстом")
        << QStringLiteral("[квадратная скобка") << QStringLiteral("<p>[квадратная скобка</p>");

    QTest::newRow("два пробела в конце строки дают жёсткий разрыв строки")
        << QStringLiteral("строка  \nвторая") << QStringLiteral("<p>строка<br>\nвторая</p>");
    QTest::newRow("обратная косая черта в конце строки даёт жёсткий разрыв строки")
        << QStringLiteral("строка\\\nвторая") << QStringLiteral("<p>строка<br>\nвторая</p>");

    QTest::newRow("таблица")
        << QStringLiteral("| Имя | Значение |\n| :--- | ---: |\n| a \\| b | **1** |\n| пусто | |")
        << QStringLiteral("<table>\n<thead>\n<tr>\n<th align=\"left\">Имя</th>\n"
                          "<th align=\"right\">Значение</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n"
                          "<td align=\"left\">a | b</td>\n<td align=\"right\"><strong>1</strong></td>\n"
                          "</tr>\n<tr>\n<td align=\"left\">пусто</td>\n"
                          "<td align=\"right\"></td>\n</tr>\n</tbody>\n</table>");
    QTest::newRow("таблица с вертикальной чертой внутри фрагмента кода")
        << QStringLiteral("| a |\n| - |\n| `x|y` |")
        << QStringLiteral("<table>\n<thead>\n<tr>\n<th>a</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n"
                          "<td><code>x|y</code></td>\n</tr>\n</tbody>\n</table>");

    QTest::newRow("разрывы строк всех видов")
        << QStringLiteral("# Заголовок\r\n\r\nТекст\rвторая строка")
        << QStringLiteral("<h1>Заголовок</h1>\n<p>Текст\nвторая строка</p>");
    QTest::newRow("эмодзи и другие письменности")
        << QStringLiteral("Привет! こんにちは 🎉")
        << QStringLiteral("<p>Привет! こんにちは 🎉</p>");

    QTest::newRow("документ из всего сразу")
        << QStringLiteral("# Отчёт\n\n**Важно.** Смотри [сайт](https://example.com).\n\n"
                          "- первый\n- второй\n\n> Цитата\n\n```python\nprint('Привет')\n```\n\n"
                          "| a | b |\n| - | - |\n| 1 | 2 |")
        << QStringLiteral("<h1>Отчёт</h1>\n<p><strong>Важно.</strong> Смотри "
                          "<a href=\"https://example.com\">сайт</a>.</p>\n<ul>\n<li>первый</li>\n"
                          "<li>второй</li>\n</ul>\n<blockquote>\n<p>Цитата</p>\n</blockquote>\n"
                          "<pre><code class=\"language-python\">print('Привет')\n</code></pre>\n"
                          "<table>\n<thead>\n<tr>\n<th>a</th>\n<th>b</th>\n</tr>\n</thead>\n"
                          "<tbody>\n<tr>\n<td>1</td>\n<td>2</td>\n</tr>\n</tbody>\n</table>");
}

void TestMarkdown::html() {
    QFETCH(QString, markdown);
    QFETCH(QString, html);
    QCOMPARE(markdownToHtml(markdown), html);
}

void TestMarkdown::specExamples_data() {
    QTest::addColumn<QString>("markdown");
    QTest::addColumn<QString>("html");
    // Строки сгенерированы из спецификаций.
    #include "spec_examples.inc"
}

void TestMarkdown::specExamples() {
    QFETCH(QString, markdown);
    QFETCH(QString, html);
    QCOMPARE(markdownToHtml(markdown), html);
}

void TestMarkdown::richText_data() {
    QTest::addColumn<QString>("markdown");
    QTest::addColumn<QString>("html");

    QTest::newRow("открытая задача имеет пустую коробку")
        << QStringLiteral("- [ ] купить хлеб")
        << QStringLiteral("<ul>\n<li>☐ купить хлеб</li>\n</ul>");
    QTest::newRow("выполненная задача имеет отмеченную коробку")
        << QStringLiteral("- [x] сделать дело")
        << QStringLiteral("<ul>\n<li>☑ сделать дело</li>\n</ul>");
    QTest::newRow("остальное то же самое")
        << QStringLiteral("# Заголовок\n\n*курсив* ~~зачёркнуто~~ [ссылка](/адрес)")
        << QStringLiteral("<h1>Заголовок</h1>\n<p><em>курсив</em> <del>зачёркнуто</del> "
                          "<a href=\"/%D0%B0%D0%B4%D1%80%D0%B5%D1%81\">ссылка</a></p>");
}

void TestMarkdown::richText() {
    QFETCH(QString, markdown);
    QFETCH(QString, html);
    QCOMPARE(markdownToHtml(markdown, MarkdownRenderOptions{RenderTarget::RichText}), html);
}

void TestMarkdown::title_data() {
    QTest::addColumn<QString>("markdown");
    QTest::addColumn<QString>("title");

    QTest::newRow("заголовок первого уровня")
        << QStringLiteral("# Отчёт за год") << QStringLiteral("Отчёт за год");
    QTest::newRow("заголовок setext") << QStringLiteral("Отчёт\n===") << QStringLiteral("Отчёт");
    QTest::newRow("разметка заголовка не является частью названия")
        << QStringLiteral("# **Жирный** и `код` [ссылка](/адрес)")
        << QStringLiteral("Жирный и код ссылка");
    QTest::newRow("заголовок другого уровня не является названием")
        << QStringLiteral("## Подзаголовок") << QStringLiteral("");
    QTest::newRow("строка блока кода не является названием")
        << QStringLiteral("```\n# не заголовок\n```") << QStringLiteral("");
    QTest::newRow("документ из абзацев не имеет названия")
        << QStringLiteral("Первый абзац\n\nВторой") << QStringLiteral("");
}

void TestMarkdown::title() {
    QFETCH(QString, markdown);
    QFETCH(QString, title);
    const QString fallback = QStringLiteral("Без названия");
    const QString expected = title.isEmpty() ? fallback : title;
    QCOMPARE(documentTitle(markdown, fallback), expected);
}

void TestMarkdown::emptyText() {
    QCOMPARE(markdownToHtml(QString()), QString());
    QCOMPARE(markdownToHtml(QStringLiteral("\n\n  \n")), QString());
    QCOMPARE(documentTitle(QString(), QStringLiteral("запасной")), QStringLiteral("запасной"));
}

void TestMarkdown::plainTextOfLink() {
    // Голый адрес и адрес в угловых скобках дают одну и ту же ссылку.
    const QString expected = QStringLiteral(
        "<p><a href=\"https://example.com\">https://example.com</a></p>");
    QCOMPARE(markdownToHtml(QStringLiteral("https://example.com")), expected);
    QCOMPARE(markdownToHtml(QStringLiteral("<https://example.com>")), expected);
}

void TestMarkdown::hostileText_data() {
    QTest::addColumn<QString>("markdown");

    QTest::newRow("много открывающих скобок") << QString(5000, QChar(u'['));
    QTest::newRow("много звёздочек") << QString(5000, QChar(u'*'));
    QTest::newRow("много амперсандов") << QString(5000, QChar(u'&'));
    QTest::newRow("много угловых скобок") << QString(3000, QChar(u'<'));
    QTest::newRow("длинное слово") << QString(20000, QChar(u'x'));
    QTest::newRow("много коротких строк") << QStringLiteral("a\n").repeated(5000);
    QTest::newRow("незакрытый блок кода") << QStringLiteral("```\n") + QString(3000, QChar(u'`'));
    QTest::newRow("одинокий суррогат") << QString(1, QChar(0xD800));
    QTest::newRow("нулевой символ") << QString(1, QChar(0x0000));
}

void TestMarkdown::hostileText() {
    QFETCH(QString, markdown);
    QElapsedTimer timer;
    timer.start();
    const QString html = markdownToHtml(markdown);
    QVERIFY(timer.elapsed() < 2000);
    // Ничего из текста не теряется: результат не пуст для непустого текста.
    QVERIFY(!html.isEmpty() || markdown.isEmpty());
}

QTEST_GUILESS_MAIN(TestMarkdown)
#include "tst_markdown.moc"
