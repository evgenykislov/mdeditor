#include "core/markdown_inline_parser.h"

namespace mdeditor::md {
namespace {

// Максимальная длина метки ссылки.
constexpr int kMaxLabelLength = 999;

// Есть ли "mailto:" или "xmpp:" перед адресом, который заканчивается в
// позиции position. Отматываемые символы перед ним являются частью адреса.
bool hasProtocol(const char* protocol, const QString& text, int position, int rewind,
                 int maxRewind) {
    const int length = QLatin1String(protocol).size();
    if (length > maxRewind - rewind) return false;
    if (text.mid(position - rewind - length, length) != QLatin1String(protocol)) return false;
    // Схема стоит в начале текста, или перед ней стоит символ, который не
    // является буквой или цифрой.
    return length == maxRewind - rewind ||
           !isAsciiAlphanumeric(text.at(position - rewind - length - 1));
}

}  // namespace

// Обрабатывает ']', который может закрывать ссылку или изображение. Когда
// текст между скобками не является ссылкой, скобка остаётся текстом.
void InlineParser::handleCloseBracket() {
    // Использовать скобку.
    ++position_;
    const int initialPosition = position_;
    if (brackets_.empty()) {
        append(InlineNode::Type::Text, QStringLiteral("]"));
        return;
    }
    const Bracket opener = brackets_.back();
    const bool isImage = opener.image;
    // Ссылка не может содержать другую ссылку.
    if (!isImage && noLinkOpeners_) {
        brackets_.pop_back();
        append(InlineNode::Type::Text, QStringLiteral("]"));
        return;
    }
    const int afterTextPosition = position_;

    QString destination;
    QString title;
    bool isLink = false;

    // Встроенная ссылка: её адрес и необязательный заголовок стоят в круглых скобках.
    if (peek() == u'(') {
        int current = position_ + 1;
        while (current < text_.size() && isSpace(text_.at(current))) ++current;
        QString rawDestination;
        const int length = scanLinkDestination(text_, current, &rawDestination);
        if (length > -1) {
            const int destinationEnd = current + length;
            int titleStart = destinationEnd;
            while (titleStart < text_.size() && isSpace(text_.at(titleStart))) ++titleStart;
            // Заголовок должен быть отделён от адреса пробельными символами.
            int titleEnd = titleStart;
            if (titleStart != destinationEnd) titleEnd += scanLinkTitle(text_, titleStart);
            int end = titleEnd;
            while (end < text_.size() && isSpace(text_.at(end))) ++end;
            if (end < text_.size() && text_.at(end) == u')') {
                position_ = end + 1;
                destination = cleanUrl(rawDestination);
                title = cleanTitle(text_.mid(titleStart, titleEnd - titleStart));
                isLink = true;
            }
        }
    }

    // Ссылка по метке: её метка стоит в скобках после текста ссылки, или
    // текст ссылки сам является меткой.
    if (!isLink) {
        position_ = afterTextPosition;
        QString label;
        bool hasLabel = false;
        const int labelLength = scanLinkLabel(text_, position_, &label);
        if (labelLength > 0) {
            position_ += labelLength;
            hasLabel = true;
        } else {
            position_ = initialPosition;
        }
        // Текст ссылки является меткой короткой ссылки. Он не ищется, когда
        // в тексте есть другая скобка.
        if ((!hasLabel || label.isEmpty()) && !opener.bracketAfter) {
            label = text_.mid(opener.position, initialPosition - opener.position - 1);
            hasLabel = label.size() <= kMaxLabelLength;
        }
        if (hasLabel && links_ != nullptr && label.size() <= kMaxLabelLength) {
            const auto found = links_->constFind(normalizeLabel(label));
            if (found != links_->constEnd()) {
                destination = found->destination;
                title = found->title;
                isLink = true;
            }
        }
    }

    if (!isLink) {
        // Скобка остаётся текстом, но она больше не может открыть ссылку.
        brackets_.pop_back();
        position_ = initialPosition;
        append(InlineNode::Type::Text, QStringLiteral("]"));
        return;
    }

    InlineNode* link = appendLink(destination, isImage ? InlineNode::Type::Image
                                                      : InlineNode::Type::Link);
    link->title = title;
    // Текст ссылки — это то, что следует за скобкой. Сама ссылка находится
    // в конце списка, пока не займёт своё место после скобки.
    InlineTree::moveNodesBetween(opener.node, link, link);
    InlineTree::insertAfter(opener.node, link);
    InlineTree::unlink(opener.node);

    // Выделение внутри текста ссылки спаривается здесь: оно не может
    // распространиться за пределы ссылки.
    processEmphasis(opener.position);
    brackets_.pop_back();
    if (!isImage) noLinkOpeners_ = true;
}

// Длина допустимого домена, который начинается в позиции start, или 0,
// когда его нет. Домен должен иметь точку, если allowShort не установлен.
// Знак подчёркивания не допускается в одном из его двух последних сегментов.
int InlineParser::domainLength(int start, bool allowShort) const {
    const int size = text_.size() - start;
    int dots = 0;
    int underscoresBeforeDot = 0;
    int underscoresAfterDot = 0;
    int i = 1;
    for (; i < size - 1; ++i) {
        int index = start + i;
        // Экранированный символ является частью домена.
        if (text_.at(index) == u'\\' && i < size - 2) ++index;
        const QChar c = text_.at(index);
        if (c == u'_') {
            ++underscoresAfterDot;
        } else if (c == u'.') {
            underscoresBeforeDot = underscoresAfterDot;
            underscoresAfterDot = 0;
            ++dots;
        } else if (!isHostCharacter(c) && c != u'-') {
            break;
        }
    }
    if ((underscoresBeforeDot > 0 || underscoresAfterDot > 0) && dots <= 10) return 0;
    if (!allowShort && dots == 0) return 0;
    return i;
}

// Конец голого адреса, который начинается в позиции start и идёт до end:
// знак препинания в конце адреса не является его частью.
int InlineParser::addressEnd(int start, int end) const {
    int opening = 0;
    int closing = 0;
    for (int i = start; i < end; ++i) {
        const QChar c = text_.at(i);
        if (c == u'<') {
            end = i;
            break;
        }
        if (c == u'(') {
            ++opening;
        } else if (c == u')') {
            ++closing;
        }
    }
    const QString punctuation = QStringLiteral("?!.,:*_~'\"");
    while (end > start) {
        const QChar c = text_.at(end - 1);
        if (c == u')') {
            // Закрывающая скобка, у которой нет открывающей, не является частью адреса.
            if (closing <= opening) break;
            --closing;
            --end;
        } else if (punctuation.contains(c)) {
            --end;
        } else if (c == u';') {
            // Символьная ссылка, такая как "&copy;", тоже не является его частью.
            int entity = end - 2;
            while (entity > start && isAsciiLetter(text_.at(entity))) --entity;
            if (entity < end - 2 && text_.at(entity) == u'&') {
                end = entity;
            } else {
                --end;
            }
        } else {
            break;
        }
    }
    return end;
}

// Адрес, который начинается с "www.": ссылка получает схему "http://".
bool InlineParser::matchWwwAutolink() {
    // Голый адрес не ищется внутри текста ссылки.
    if (!brackets_.empty()) return false;
    const int start = position_;
    // Адрес должен быть отделён от текста перед ним. Прямо перед ним могут
    // стоять только символы, которыми может заканчиваться разметка.
    if (start > 0) {
        const QChar before = text_.at(start - 1);
        if (!QStringLiteral("*_~(").contains(before) && !isSpace(before)) return false;
    }
    if (text_.mid(start, 4) != QLatin1String("www.")) return false;
    const int domain = domainLength(start, false);
    if (domain == 0) return false;
    int end = start + domain;
    while (end < text_.size() && !isSpace(text_.at(end)) && text_.at(end) != u'<') ++end;
    end = addressEnd(start, end);
    if (end == start) return false;

    const QString address = text_.mid(start, end - start);
    InlineNode* link = appendLink(QStringLiteral("http://") + address);
    InlineTree::appendChild(link, append(InlineNode::Type::Text, address));
    position_ = end;
    return true;
}

// Адрес со схемой http, https или ftp.
bool InlineParser::matchUrlAutolink() {
    if (!brackets_.empty()) return false;
    const int colon = position_;
    if (text_.mid(colon + 1, 2) != QLatin1String("//")) return false;
    // Схема уже записана как текст: она берётся обратно оттуда.
    int rewind = 0;
    while (rewind < colon && isAsciiLetter(text_.at(colon - rewind - 1))) ++rewind;
    const QString scheme = text_.mid(colon - rewind, rewind + 1).toLower();
    if (scheme != QLatin1String("http:") && scheme != QLatin1String("https:") &&
        scheme != QLatin1String("ftp:")) {
        return false;
    }
    const int hostStart = colon + 3;
    if (hostStart >= text_.size() || !isHostCharacter(text_.at(hostStart))) return false;
    const int domain = domainLength(hostStart, true);
    if (domain == 0) return false;
    const int start = colon - rewind;
    int end = hostStart + domain;
    while (end < text_.size() && !isSpace(text_.at(end)) && text_.at(end) != u'<') ++end;
    end = addressEnd(start, end);
    if (end == start) return false;

    InlineNode* last = root_->lastChild;
    if (rewind > 0 && last != nullptr && last->type == InlineNode::Type::Text) {
        last->literal.chop(rewind);
        if (last->literal.isEmpty()) InlineTree::unlink(last);
    }
    const QString address = text_.mid(start, end - start);
    InlineNode* link = appendLink(address);
    InlineTree::appendChild(link, append(InlineNode::Type::Text, address));
    position_ = end;
    return true;
}

// Адреса электронной почты в тексте: они не ищутся внутри ссылок, где текст
// уже является частью ссылки.
void InlineParser::linkEmailAddresses() { linkEmailAddressesIn(root_); }

void InlineParser::linkEmailAddressesIn(InlineNode* parent) {
    // Текст, который разбили символы разметки, соединяется обратно: в адресе
    // могут быть такие символы.
    for (InlineNode* node = parent->firstChild; node != nullptr; node = node->next) {
        if (node->type != InlineNode::Type::Text) continue;
        while (node->next != nullptr && node->next->type == InlineNode::Type::Text) {
            node->literal += node->next->literal;
            InlineTree::unlink(node->next);
        }
    }

    InlineNode* node = parent->firstChild;
    while (node != nullptr) {
        InlineNode* next = node->next;
        if (node->type == InlineNode::Type::Text) {
            linkEmailAddressInText(node);
            next = node->next;
        }
        node = next;
    }
}

// Ищет адреса электронной почты в тексте узла. Узел разделяется: он
// оставляет себе текст перед первым адресом, а node заменяется узлом,
// который содержит текст после него.
void InlineParser::linkEmailAddressInText(InlineNode*& node) {
    const QString data = node->literal;
    // Поиск продолжается в части текста, которая начинается в позиции start.
    // '@' ищется от смещения offset внутри неё.
    int start = 0;
    int offset = 0;
    int remaining = data.size();
    while (true) {
        if (offset >= remaining) break;
        const int foundAt = data.indexOf(u'@', start + offset);
        if (foundAt == -1) break;
        int maxRewind = foundAt - (start + offset);
        int dots = 0;
        bool addMailto = true;
        bool isXmpp = false;

        // Часть перед '@' сканируется заново, когда после неё найден другой '@'.
        bool restart = true;
        while (restart) {
            restart = false;

            // Сколько символов перед '@' являются частью адреса.
            int rewind = 0;
            for (rewind = 0; rewind < maxRewind; ++rewind) {
                const QChar c = data.at(start + offset + maxRewind - rewind - 1);
                if (isAsciiAlphanumeric(c) || QStringLiteral(".+-_").contains(c)) continue;
                if (c == u':') {
                    const int at = start + offset + maxRewind;
                    if (hasProtocol("mailto:", data, at, rewind, maxRewind)) {
                        addMailto = false;
                        continue;
                    }
                    if (hasProtocol("xmpp:", data, at, rewind, maxRewind)) {
                        addMailto = false;
                        isXmpp = true;
                        continue;
                    }
                }
                break;
            }
            // Ничто перед '@' не может быть частью адреса.
            if (rewind == 0) {
                offset += maxRewind + 1;
                break;
            }

            // Адрес продолжается после '@' до символа, которого в нём быть не может.
            const int at = start + offset + maxRewind;
            int length = 1;
            for (; length < remaining - offset - maxRewind; ++length) {
                const QChar c = data.at(at + length);
                if (isAsciiAlphanumeric(c)) continue;
                if (c == u'@') {
                    // Адрес ищется заново после этого '@'.
                    offset += maxRewind + 1;
                    maxRewind = length - 1;
                    restart = true;
                    break;
                }
                if (c == u'.' && length < remaining - offset - maxRewind - 1 &&
                    isAsciiAlphanumeric(data.at(at + length + 1))) {
                    ++dots;
                } else if (c == u'/' && isXmpp) {
                    continue;
                } else if (c != u'-' && c != u'_') {
                    break;
                }
            }
            if (restart) continue;

            // Домен адреса имеет точку и не заканчивается дефисом или знаком
            // подчёркивания.
            const QChar last = data.at(at + length - 1);
            if (length < 2 || dots == 0 || (!isAsciiLetter(last) && last != u'.')) {
                offset += maxRewind + length;
                break;
            }
            const int linkLength = addressEnd(at, at + length) - at;
            if (linkLength == 0) {
                offset += maxRewind + 1;
                break;
            }

            const QString address = data.mid(at - rewind, linkLength + rewind);
            InlineNode* link =
                appendLink(addMailto ? QStringLiteral("mailto:") + address : address);
            InlineTree::appendChild(link, append(InlineNode::Type::Text, address));
            InlineTree::insertAfter(node, link);
            InlineNode* rest = append(InlineNode::Type::Text, data.mid(at + linkLength));
            InlineTree::insertAfter(link, rest);

            node->literal = data.left(at - rewind);
            node = rest;
            start += offset + maxRewind + linkLength;
            remaining -= offset + maxRewind + linkLength;
            offset = 0;
        }
    }
}

}  // namespace mdeditor::md
