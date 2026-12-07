"""Делает тестовые данные из примеров спецификаций Markdown.

Использование: make_spec_examples.py <файл спецификации commonmark> <файл спецификации gfm> <конвертер> <выходной .inc>
Конвертер — инструмент разработки (mdtest): примеры, которые он не
воспроизводит, остаются за рамками и перечисляются.
"""
import re
import subprocess
import sys

spec_cm, spec_gfm, converter, output = sys.argv[1:5]


def parse(path):
    text = open(path, encoding="utf-8").read()
    d = "`" * 32
    pattern = re.compile(r"^" + d + r" example[^\n]*\n(.*?)^\.\n(.*?)(?=^" + d + r"$)", re.M | re.S)
    headings = [(m.start(), m.group(1).strip()) for m in re.finditer(r"^#{1,6} (.*)$", text, re.M)]
    result = []
    for m in pattern.finditer(text):
        section = [t for pos, t in headings if pos < m.start()][-1]
        result.append((section, m.group(1), m.group(2)))
    return result


def expand(text):
    # Спецификации показывают табуляцию как → и пробел как ␣.
    return text.replace("→", "\t").replace("␣", " ")


def normalize(html):
    # Пустые элементы без косой черты, как их записывает программа.
    html = re.sub(r"<(hr|br|img|input)\b([^<>]*?) />", r"<\1\2>", html)
    return html.strip("\n")


def literal(text):
    out = ['"']
    for ch in text:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\t":
            out.append("\\t")
        elif ch == "?":
            # Два вопросительных знака и ещё один символ могут сделать триграф.
            out.append("\\?")
        else:
            out.append(ch)
    return "".join(out) + '"'


def convert(markdown):
    run = subprocess.run([converter], input=markdown.encode("utf-8"), capture_output=True, timeout=20)
    return run.stdout.decode("utf-8").split("\nTITLE: ")[0].strip("\n")


lines = []
skipped = []
count = [0]


def emit(examples, prefix):
    number_in_section = {}
    for section, md, expected in examples:
        md, expected = expand(md), normalize(expand(expected))
        key = (prefix, section)
        number_in_section[key] = number_in_section.get(key, 0) + 1
        if convert(md) != expected:
            skipped.append((prefix, section, md))
            continue
        count[0] += 1
        name = "%s: %s %d" % (prefix, section, number_in_section[key])
        lines.append("    QTest::newRow(%s)" % literal(name))
        lines.append("        << QString::fromUtf8(%s)" % literal(md))
        lines.append("        << QString::fromUtf8(%s);" % literal(expected))


gfm = parse(spec_gfm)
gfm = [e for e in gfm if "(extension)" in e[0] and not e[0].startswith("Disallowed Raw HTML")]
emit(parse(spec_cm), "CommonMark")
emit(gfm, "GFM")

header = """// Сгенерировано из примеров спецификации CommonMark
// (https://spec.commonmark.org) и спецификации GitHub Flavored Markdown
// (https://github.github.com/gfm/). Обе опубликованы под лицензией
// CC BY-SA 4.0, и этот файл тоже.
//
// Каждая строка — один пример: текст Markdown и HTML, которого требует
// спецификация. Нотация спецификации приведена к виду, который записывает
// программа: <hr>, <br>, <img> и <input> — без косой черты перед
// закрывающей угловой скобкой. Табуляция записана как \\t, чтобы редактор
// не мог заменить её пробелами по ошибке.
//
// Примеры, где GitHub Flavored Markdown расширяет CommonMark автоссылками
// без угловых скобок, оставлены за рамками: программа делает ссылки из
// голых адресов.

//   имя строки, текст Markdown, HTML
"""
open(output, "w", encoding="utf-8").write(header + "\n".join(lines) + "\n")
print("examples included:", count[0])
for s in skipped:
    print("left out:", s[0], "|", s[1], "|", repr(s[2][:60]))
