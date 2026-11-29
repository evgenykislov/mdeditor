#include "core/markdown_inline.h"

#include <QChar>

namespace mdeditor::md {
namespace {

// Именованные символьные ссылки HTML 5. Определения сгенерированы.
#include "core/html_entities.inc"

constexpr int kHtmlEntityCount = static_cast<int>(sizeof(kHtmlEntities) / sizeof(kHtmlEntities[0]));

bool isInRange(uint value, char first, char last) {
    return value >= static_cast<uint>(first) && value <= static_cast<uint>(last);
}

bool isAsciiLetter(uint code) { return isInRange(code, 'a', 'z') || isInRange(code, 'A', 'Z'); }

bool isAsciiDigit(uint code) { return isInRange(code, '0', '9'); }

bool isAsciiAlphanumeric(uint code) { return isAsciiLetter(code) || isAsciiDigit(code); }

bool isAsciiPunctuation(uint code) {
    return isInRange(code, '!', '/') || isInRange(code, ':', '@') ||
           isInRange(code, '[', '`') || isInRange(code, '{', '~');
}

// Пробельные символы, как их знают сканеры ссылок и HTML-тегов: пробел,
// табуляция, разрыв строки или разрыв страницы.
bool isSpace(QChar character) {
    switch (character.unicode()) {
    case u' ':
    case u'\t':
    case u'\n':
    case u'\v':
    case u'\f':
    case u'\r':
        return true;
    default:
        return false;
    }
}

// Пробельный символ, как его знают правила выделения: пробел категории
// Unicode Zs, табуляция или разрыв строки.
bool isWhitespace(uint code) {
    if (code >= 0x09 && code <= 0x0D) return true;
    return QChar::category(code) == QChar::Separator_Space;
}

// Символ пунктуации или символов, как его знают правила выделения: знак
// препинания ASCII или символ Unicode категорий P или S.
bool isPunctuationOrSymbol(uint code) {
    if (code < 0x80) return isAsciiPunctuation(code);
    switch (QChar::category(code)) {
    case QChar::Punctuation_Connector:
    case QChar::Punctuation_Dash:
    case QChar::Punctuation_Open:
    case QChar::Punctuation_Close:
    case QChar::Punctuation_InitialQuote:
    case QChar::Punctuation_FinalQuote:
    case QChar::Punctuation_Other:
    case QChar::Symbol_Math:
    case QChar::Symbol_Currency:
    case QChar::Symbol_Modifier:
    case QChar::Symbol_Other:
        return true;
    default:
        return false;
    }
}

// Символ перед позицией position как кодовая точка. Начало текста считается
// разрывом строки.
uint characterBefore(const QString& text, int position) {
    if (position == 0) return u'\n';
    const uint code = text.at(position - 1).unicode();
    // Символ вне основной многоязычной плоскости занимает две единицы.
    if (QChar::isLowSurrogate(code) && position >= 2) {
        return QChar::surrogateToUcs4(text.at(position - 2), text.at(position - 1));
    }
    return code;
}

// Символ в позиции position как кодовая точка. Конец текста считается
// разрывом строки.
uint characterAfter(const QString& text, int position) {
    if (position >= text.size()) return u'\n';
    const uint code = text.at(position).unicode();
    if (QChar::isHighSurrogate(code) && position + 1 < text.size()) {
        return QChar::surrogateToUcs4(text.at(position), text.at(position + 1));
    }
    return code;
}

void appendCodePoint(QString* text, uint code) {
    if (QChar::requiresSurrogates(code)) {
        text->append(QChar::highSurrogate(code));
        text->append(QChar::lowSurrogate(code));
    } else {
        text->append(QChar(static_cast<ushort>(code)));
    }
}

int compareNames(const QString& name, const char* entity) {
    for (int index = 0; index < name.size(); ++index) {
        const int difference = static_cast<int>(name.at(index).unicode()) -
                               static_cast<int>(static_cast<uchar>(entity[index]));
        if (difference != 0) return difference;
    }
    // Имена равны, когда на этом месте заканчивается и имя сущности.
    return entity[name.size()] == '\0' ? 0 : -1;
}

// Кодовые точки именованной символьной ссылки или nullptr, когда имя неизвестно.
const uint* findEntity(const QString& name) {
    int low = 0;
    int high = kHtmlEntityCount - 1;
    while (low <= high) {
        const int middle = low + (high - low) / 2;
        const int difference = compareNames(name, kHtmlEntities[middle].name);
        if (difference == 0) return kHtmlEntities[middle].codePoints;
        if (difference < 0) {
            high = middle - 1;
        } else {
            low = middle + 1;
        }
    }
    return nullptr;
}

// Длина "scheme:", которая начинается в позиции position, или 0. Схема
// состоит из двух — тридцати двух символов.
int uriSchemeLength(const QString& text, int position) {
    const int size = text.size();
    if (position >= size || !isAsciiLetter(text.at(position).unicode())) return 0;
    int current = position + 1;
    while (current < size) {
        const uint code = text.at(current).unicode();
        if (isAsciiAlphanumeric(code) || code == static_cast<uint>('.') ||
            code == static_cast<uint>('+') || code == static_cast<uint>('-')) {
            ++current;
        } else {
            break;
        }
    }
    const int length = current - position;
    if (length < 2 || length > 32 || current >= size || text.at(current) != u':') return 0;
    return length + 1;
}

// Длина метки доменного имени, которая начинается в позиции position, или 0.
// Метка состоит из одной — шестидесяти трёх букв и цифр с дефисами между
// ними.
int domainLabelLength(const QString& text, int position) {
    const int size = text.size();
    if (position >= size || !isAsciiAlphanumeric(text.at(position).unicode())) return 0;
    int current = position + 1;
    while (current < size && current - position < 63) {
        const uint code = text.at(current).unicode();
        if (isAsciiAlphanumeric(code) || code == static_cast<uint>('-')) {
            ++current;
        } else {
            break;
        }
    }
    return isAsciiAlphanumeric(text.at(current - 1).unicode()) ? current - position : 0;
}

// Длина имени атрибута HTML-тега, или 0.
int attributeNameLength(const QString& text, int position) {
    const int size = text.size();
    if (position >= size) return 0;
    const uint first = text.at(position).unicode();
    if (!isAsciiLetter(first) && first != static_cast<uint>('_') &&
        first != static_cast<uint>(':')) {
        return 0;
    }
    int current = position + 1;
    while (current < size) {
        const uint code = text.at(current).unicode();
        if (isAsciiAlphanumeric(code) || code == static_cast<uint>(':') ||
            code == static_cast<uint>('.') || code == static_cast<uint>('_') ||
            code == static_cast<uint>('-')) {
            ++current;
        } else {
            break;
        }
    }
    return current - position;
}

// Символы, которые не могут быть частью значения атрибута, когда значение
// не взято в кавычки.
bool endsUnquotedValue(QChar character) {
    return isSpace(character) || QStringLiteral("\"'=<>`").contains(character);
}

// Длина значения атрибута, которое начинается в позиции position, или 0.
// Значение взято в кавычки или является последовательностью символов без
// пробельных.
int attributeValueLength(const QString& text, int position) {
    const int size = text.size();
    if (position >= size) return 0;
    const QChar first = text.at(position);
    if (first == u'"' || first == u'\'') {
        const int end = text.indexOf(first, position + 1);
        return end == -1 ? 0 : end + 1 - position;
    }
    int current = position;
    while (current < size && !endsUnquotedValue(text.at(current))) ++current;
    return current - position;
}

// Длина одного атрибута открывающего тега: пробельные символы, имя и
// необязательное значение. Возвращает 0, когда в позиции position атрибута нет.
int attributeLength(const QString& text, int position) {
    const int size = text.size();
    int current = position;
    while (current < size && isSpace(text.at(current))) ++current;
    // Между частями тега должны быть пробельные символы.
    if (current == position) return 0;
    const int name = attributeNameLength(text, current);
    if (name == 0) return 0;
    current += name;
    // Значение необязательно.
    int afterName = current;
    while (afterName < size && isSpace(text.at(afterName))) ++afterName;
    if (afterName < size && text.at(afterName) == u'=') {
        int value = afterName + 1;
        while (value < size && isSpace(text.at(value))) ++value;
        const int length = attributeValueLength(text, value);
        // Без значения весь тег недопустим, поэтому '=' остаётся там, где
        // тег должен закончиться.
        if (length > 0) current = value + length;
    }
    return current - position;
}

// <tagname attribute* space* [/]>
int openTagLength(const QString& text, int position) {
    const int size = text.size();
    int current = position + 1;
    const int name = tagNameLength(text, current);
    if (name == 0) return 0;
    current += name;
    for (int attribute = attributeLength(text, current); attribute > 0;
         attribute = attributeLength(text, current)) {
        current += attribute;
    }
    while (current < size && isSpace(text.at(current))) ++current;
    if (current < size && text.at(current) == u'/') ++current;
    return current < size && text.at(current) == u'>' ? current + 1 - position : 0;
}

// </tagname space*>
int closeTagLength(const QString& text, int position) {
    const int size = text.size();
    int current = position + 2;
    const int name = tagNameLength(text, current);
    if (name == 0) return 0;
    current += name;
    while (current < size && isSpace(text.at(current))) ++current;
    return current < size && text.at(current) == u'>' ? current + 1 - position : 0;
}

// "<!--" + текст + "-->". Текст не начинается с ">" или "->" и не заканчивается
// на "-". Позиция находится на "<!".
int commentLength(const QString& text, int position) {
    const int size = text.size();
    if (position + 3 >= size || text.at(position + 2) != u'-' || text.at(position + 3) != u'-') {
        return 0;
    }
    int current = position + 4;
    // Самые короткие комментарии — "<!-->" и "<!--->".
    if (current < size && text.at(current) == u'>') return current + 1 - position;
    if (current + 1 < size && text.at(current) == u'-' && text.at(current + 1) == u'>') {
        return current + 2 - position;
    }
    while (current < size) {
        // Всё, что не является дефисом, — часть комментария.
        while (current < size && text.at(current) != u'-') ++current;
        if (current == size) return 0;
        // Один дефис, за которым следует символ, не являющийся дефисом, —
        // часть комментария.
        if (current + 1 < size && text.at(current + 1) != u'-') {
            current += 2;
            continue;
        }
        // Два дефиса, за которыми следует символ, не являющийся концом
        // комментария, — тоже часть комментария.
        if (current + 2 < size && text.at(current + 2) != u'>') {
            current += 3;
            continue;
        }
        // Теперь за этим может следовать только "-->". Комментарий не может
        // заканчиваться дефисом.
        return current + 2 < size && text.at(current + 2) == u'>' ? current + 3 - position : 0;
    }
    return 0;
}

// Длина текста до маркера, начиная с позиции position.
int upToMarker(const QString& text, int position, const QString& marker) {
    const int found = text.indexOf(marker, position);
    return found == -1 ? 0 : found + marker.size() - position;
}

// "<![CDATA[" + текст + "]]>". Текст не может содержать "]]>". Позиция находится на "<!".
int cdataLength(const QString& text, int position) {
    if (text.mid(position, 9) != QStringLiteral("<![CDATA[")) return 0;
    const int rest = upToMarker(text, position + 9, QStringLiteral("]]>"));
    return rest == 0 ? 0 : 9 + rest;
}

// Длина автоссылки на адрес электронной почты, которая следует за '<' в
// позиции position, или 0.
int emailAutolinkLength(const QString& text, int position) {
    const int size = text.size();
    const QString localCharacters = QStringLiteral(".!#$%&'*+/=?^_`{|}~-");
    int current = position;
    while (current < size) {
        const uint code = text.at(current).unicode();
        if (isAsciiAlphanumeric(code) ||
            localCharacters.contains(QChar(static_cast<uchar>(code)))) {
            ++current;
        } else {
            break;
        }
    }
    if (current == position || current >= size || text.at(current) != u'@') return 0;
    ++current;
    while (true) {
        const int label = domainLabelLength(text, current);
        if (label == 0) return 0;
        current += label;
        if (current < size && text.at(current) == u'.') {
            ++current;
            continue;
        }
        break;
    }
    if (current >= size || text.at(current) != u'>') return 0;
    return current + 1 - position;
}

}  // namespace

bool decodeEntity(const QString& text, int position, QString* decoded, int* end) {
    const int size = text.size();
    int current = position + 1;
    if (current >= size) return false;

    if (text.at(current) == u'#') {
        ++current;
        const bool isHex = current < size && (text.at(current) == u'x' || text.at(current) == u'X');
        if (isHex) ++current;
        const uint base = isHex ? 16 : 10;
        const int digitsStart = current;
        uint code = 0;
        while (current < size && current - digitsStart < 8) {
            const QChar c = text.at(current);
            int digit = -1;
            if (isHex && c.isLetter()) {
                // Цифрами шестнадцатеричного числа могут быть буквы.
                const uint letter = c.toLower().unicode();
                digit = letter >= u'a' && letter <= u'f' ? letter - u'a' + 10 : -1;
            } else if (isAsciiDigit(c.unicode())) {
                digit = c.digitValue();
            }
            if (digit < 0) break;
            code = code * base + static_cast<uint>(digit);
            ++current;
        }
        if (current == digitsStart || current >= size || text.at(current) != u';') return false;
        // Число, слишком большое для символа, не является символьной
        // ссылкой. Цикл останавливается после восьми цифр, что больше, чем
        // нужно самому большому символу, поэтому такое число не доходит до
        // точки с запятой.
        if (code > 0x10FFFF) return false;
        // Ноль и суррогаты не означают символы.
        if (code == 0 || (code >= 0xD800 && code <= 0xDFFF)) code = 0xFFFD;
        decoded->clear();
        appendCodePoint(decoded, code);
        *end = current + 1;
        return true;
    }

    // Именованная ссылка: её имя должно быть известным и заканчиваться точкой
    // с запятой.
    const int semicolon = text.indexOf(u';', current);
    // Самое длинное имя таблицы — тридцать один символ.
    if (semicolon == -1 || semicolon - current > 31) return false;
    const uint* codePoints = findEntity(text.mid(current, semicolon - current));
    if (codePoints == nullptr) return false;
    decoded->clear();
    appendCodePoint(decoded, codePoints[0]);
    if (codePoints[1] != 0) appendCodePoint(decoded, codePoints[1]);
    *end = semicolon + 1;
    return true;
}

QString escapeHtml(const QString& text) {
    QString escaped;
    escaped.reserve(text.size());
    for (const QChar c : text) {
        switch (c.unicode()) {
        case '&':
            escaped += QStringLiteral("&amp;");
            break;
        case '<':
            escaped += QStringLiteral("&lt;");
            break;
        case '>':
            escaped += QStringLiteral("&gt;");
            break;
        case '"':
            escaped += QStringLiteral("&quot;");
            break;
        default:
            escaped += c;
        }
    }
    return escaped;
}

QString encodeUrl(const QString& url) {
    static const char* const hexDigits = "0123456789ABCDEF";
    // Символы, которые остаются в адресе как есть.
    const QString kept = QStringLiteral("!#$%&'()*+,-./:;=?@_~");
    QString encoded;
    encoded.reserve(url.size());
    for (int index = 0; index < url.size(); ++index) {
        uint code = url.at(index).unicode();
        QString character;
        if (QChar::isHighSurrogate(code) && index + 1 < url.size() &&
            QChar::isLowSurrogate(url.at(index + 1).unicode())) {
            character = url.mid(index, 2);
            code = QChar::surrogateToUcs4(url.at(index), url.at(index + 1));
            ++index;
        } else {
            character = QChar(static_cast<ushort>(code));
        }
        if (code < 0x80) {
            const QChar ascii(static_cast<uchar>(code));
            if (isAsciiAlphanumeric(code) || kept.contains(ascii)) {
                encoded += character;
                continue;
            }
        }
        for (const char byte : character.toUtf8()) {
            const auto value = static_cast<uchar>(byte);
            encoded += QChar(u'%');
            encoded += QChar(hexDigits[value >> 4]);
            encoded += QChar(hexDigits[value & 0x0F]);
        }
    }
    return encoded;
}

QString cleanUrl(const QString& url) { return unescapeText(url.trimmed()); }

QString cleanTitle(const QString& title) {
    if (title.isEmpty()) return QString();
    const QChar first = title.at(0);
    const QChar last = title.at(title.size() - 1);
    // Кавычки вокруг заголовка не являются его частью.
    const bool isQuoted =
        (first == u'"' && last == u'"') || (first == u'\'' && last == u'\'') ||
        (first == u'(' && last == u')');
    return unescapeText(isQuoted ? title.mid(1, title.size() - 2) : title);
}

QString unescapeText(const QString& text) {
    QString result;
    for (int position = 0; position < text.size();) {
        const QChar c = text.at(position);
        if (c == u'\\' && position + 1 < text.size() &&
            isAsciiPunctuation(text.at(position + 1).unicode())) {
            result += text.at(position + 1);
            position += 2;
            continue;
        }
        if (c == u'&') {
            QString decoded;
            int end = 0;
            if (decodeEntity(text, position, &decoded, &end)) {
                result += decoded;
                position = end;
                continue;
            }
        }
        result += c;
        ++position;
    }
    return result;
}

int tagNameLength(const QString& text, int position) {
    const int size = text.size();
    if (position >= size || !isAsciiLetter(text.at(position).unicode())) return 0;
    int current = position + 1;
    while (current < size) {
        const uint code = text.at(current).unicode();
        if (isAsciiAlphanumeric(code) || code == static_cast<uint>('-')) {
            ++current;
        } else {
            break;
        }
    }
    return current - position;
}

int htmlLength(const QString& text, int position) {
    const int size = text.size();
    if (position + 1 >= size || text.at(position) != u'<') return 0;
    const QChar second = text.at(position + 1);
    if (second == u'/') return closeTagLength(text, position);
    if (second == u'?') {
        // Инструкция обработки: "<?" + текст + "?>". Текст может содержать
        // собственные '>' и '?'.
        const int found = text.indexOf(QStringLiteral("?>"), position + 2);
        return found == -1 ? 0 : found + 2 - position;
    }
    if (second != u'!') return openTagLength(text, position);
    if (position + 2 >= size) return 0;
    const QChar third = text.at(position + 2);
    if (third == u'-') return commentLength(text, position);
    if (third == u'[') return cdataLength(text, position);
    // Объявление: "<!" + буквы + текст + ">".
    if (!isAsciiLetter(third.unicode())) return 0;
    const int found = text.indexOf(u'>', position + 2);
    return found == -1 ? 0 : found + 1 - position;
}

int autolinkLength(const QString& text, int position, bool* isEmail) {
    const int size = text.size();
    // URI: "<scheme:" + текст + ">". Текст не содержит пробельных символов
    // и угловых скобок.
    const int scheme = uriSchemeLength(text, position + 1);
    if (scheme > 0) {
        int current = position + 1 + scheme;
        while (current < size && text.at(current) != u'>' && text.at(current).unicode() > 0x20) {
            ++current;
        }
        if (current < size && text.at(current) == u'>') {
            *isEmail = false;
            return current + 1 - position;
        }
    }
    // Адрес электронной почты: "<" + локальная часть + "@" + домен + ">".
    const int address = emailAutolinkLength(text, position + 1);
    *isEmail = address > 0;
    return address > 0 ? address + 1 : 0;
}

int delimiterRunLength(const QString& text, int position, bool* canOpen, bool* canClose) {
    const int size = text.size();
    const QChar character = text.at(position);
    int end = position;
    while (end < size && text.at(end) == character) ++end;
    const uint before = characterBefore(text, position);
    const uint after = characterAfter(text, end);
    const bool beforeIsWhitespace = isWhitespace(before);
    const bool beforeIsPunctuation = isPunctuationOrSymbol(before);
    const bool afterIsWhitespace = isWhitespace(after);
    const bool afterIsPunctuation = isPunctuationOrSymbol(after);
    const bool leftFlanking = !afterIsWhitespace &&
                              (!afterIsPunctuation || beforeIsWhitespace || beforeIsPunctuation);
    const bool rightFlanking = !beforeIsWhitespace &&
                               (!beforeIsPunctuation || afterIsWhitespace || afterIsPunctuation);
    if (character == u'_') {
        *canOpen = leftFlanking && (!rightFlanking || beforeIsPunctuation);
        *canClose = rightFlanking && (!leftFlanking || afterIsPunctuation);
    } else {
        *canOpen = leftFlanking;
        *canClose = rightFlanking;
    }
    return end - position;
}

int codeSpanEnd(const QString& text, int from, int runLength) {
    int position = from;
    while (position < text.size()) {
        if (text.at(position) != u'`') {
            ++position;
            continue;
        }
        int end = position;
        while (end < text.size() && text.at(end) == u'`') ++end;
        if (end - position == runLength) return position;
        position = end;
    }
    return -1;
}

int htmlTagEnd(const QString& text, int position) {
    const int length = htmlLength(text, position);
    return length == 0 ? -1 : position + length;
}

int scanLinkDestination(const QString& text, int position, QString* destination) {
    const int size = text.size();
    int current = position;
    if (current < size && text.at(current) == u'<') {
        ++current;
        bool isClosed = false;
        while (current < size) {
            const QChar c = text.at(current);
            if (c == u'>') {
                isClosed = true;
                ++current;
                break;
            }
            if (c == u'\\') {
                // Экранирование может покрыть следующий символ, но разрыв
                // строки не может находиться внутри угловых скобок.
                if (current + 1 < size && text.at(current + 1) != u'\n') {
                    current += 2;
                } else {
                    return -1;
                }
            } else if (c == u'\n' || c == u'<') {
                return -1;
            } else {
                ++current;
            }
        }
        if (!isClosed) return -1;
        *destination = text.mid(position + 1, current - position - 2);
        return current - position;
    }

    int depth = 0;
    while (current < size) {
        const QChar c = text.at(current);
        if (c == u'\\' && current + 1 < size &&
            isAsciiPunctuation(text.at(current + 1).unicode())) {
            current += 2;
        } else if (c == u'(') {
            // Круглые скобки являются частью адреса, когда они сбалансированы.
            ++depth;
            ++current;
            if (depth > 32) return -1;
        } else if (c == u')') {
            if (depth == 0) break;
            --depth;
            ++current;
        } else if (isSpace(c)) {
            // Адрес не может быть пустым.
            if (current == position) return -1;
            break;
        } else {
            ++current;
        }
    }
    // Адрес не может доходить до конца текста: после определения или
    // встроенной ссылки всегда есть что-то ещё.
    if (depth != 0 || current == size) return -1;
    *destination = text.mid(position, current - position);
    return current - position;
}

int scanLinkTitle(const QString& text, int position) {
    const int size = text.size();
    if (position >= size) return 0;
    const QChar opening = text.at(position);
    QChar closing;
    if (opening == u'"' || opening == u'\'') {
        closing = opening;
    } else if (opening == u'(') {
        closing = u')';
    } else {
        return 0;
    }
    int current = position + 1;
    while (current < size) {
        const QChar c = text.at(current);
        if (c == u'\\' && current + 1 < size) {
            current += 2;
            continue;
        }
        if (c == closing) return current + 1 - position;
        // Заголовок в круглых скобках не может содержать открывающую круглую скобку.
        if (c == opening) return 0;
        ++current;
    }
    return 0;
}

int scanLinkLabel(const QString& text, int position, QString* label) {
    const int size = text.size();
    if (position >= size || text.at(position) != u'[') return 0;
    int current = position + 1;
    int length = 0;
    while (current < size) {
        const QChar c = text.at(current);
        // Метка заканчивается на первой закрывающей скобке. Открывающая
        // скобка не может быть её частью.
        if (c == u']') {
            *label = text.mid(position + 1, current - position - 1).trimmed();
            return current + 1 - position;
        }
        if (c == u'[') return 0;
        if (c == u'\\' && current + 1 < size &&
            isAsciiPunctuation(text.at(current + 1).unicode())) {
            ++length;
            ++current;
        }
        ++length;
        ++current;
        if (length > 999) return 0;
    }
    return 0;
}

QString normalizeLabel(const QString& label) {
    QString normalized = label.toCaseFolded();
    // Полное свёртывание регистра немецкой эсцет (ß) даёт "ss". Свёртывание
    // регистра само по себе оставляет её как строчную заглавную эсцет.
    normalized.replace(QChar(0x00DF), QStringLiteral("ss"));
    return normalized.simplified();
}

}  // namespace mdeditor::md
