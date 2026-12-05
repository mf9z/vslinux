#include "GdbMiParser.h"

namespace {

class Reader
{
public:
    explicit Reader(QStringView s)
        : m_s(s)
    {
    }

    bool atEnd() const { return m_pos >= m_s.size(); }
    QChar peek() const { return atEnd() ? QChar() : m_s.at(m_pos); }
    void skip() { ++m_pos; }

    QString identifier()
    {
        const qsizetype start = m_pos;
        while (!atEnd()) {
            const QChar c = m_s.at(m_pos);
            if (c == u'=' || c == u',' || c == u'}' || c == u']' || c == u'{' || c == u'[')
                break;
            ++m_pos;
        }
        return m_s.mid(start, m_pos - start).toString();
    }

    QVariant value()
    {
        const QChar c = peek();
        if (c == u'"') {
            qsizetype consumed = 0;
            QString s = GdbMiParser::unescape(m_s.mid(m_pos), &consumed);
            m_pos += consumed;
            return s;
        }
        if (c == u'{')
            return tuple();
        if (c == u'[')
            return list();
        return identifier();
    }

    QVariantMap tuple()
    {
        QVariantMap m;
        skip(); // {
        while (!atEnd() && peek() != u'}') {
            const QString key = identifier();
            if (peek() == u'=')
                skip();
            insert(m, key, value());
            if (peek() == u',')
                skip();
        }
        skip(); // }
        return m;
    }

    QVariantList list()
    {
        QVariantList l;
        skip(); // [
        while (!atEnd() && peek() != u']') {
            const QChar c = peek();
            if (c == u'"' || c == u'{' || c == u'[') {
                l.append(value());
            } else {
                // key=value list element (e.g. frame={...}) -> keep as single-entry map
                const QString key = identifier();
                if (peek() == u'=')
                    skip();
                QVariantMap m;
                m.insert(key, value());
                l.append(m);
            }
            if (peek() == u',')
                skip();
        }
        skip(); // ]
        return l;
    }

    QVariantMap results()
    {
        QVariantMap m;
        while (!atEnd()) {
            if (peek() == u',')
                skip();
            const QString key = identifier();
            if (key.isEmpty())
                break;
            if (peek() == u'=')
                skip();
            insert(m, key, value());
        }
        return m;
    }

private:
    static void insert(QVariantMap &m, const QString &key, const QVariant &v)
    {
        // Repeated keys (rare) become a list.
        auto it = m.find(key);
        if (it == m.end()) {
            m.insert(key, v);
        } else if (it->typeId() == QMetaType::QVariantList && v.typeId() != QMetaType::QVariantList) {
            QVariantList l = it->toList();
            l.append(v);
            *it = l;
        } else {
            *it = QVariantList{*it, v};
        }
    }

    QStringView m_s;
    qsizetype m_pos = 0;
};

} // namespace

QVariant MiRecord::value(const QString &path) const
{
    QVariant cur = results;
    for (const QString &part : path.split(u'.')) {
        if (cur.typeId() == QMetaType::QVariantMap)
            cur = cur.toMap().value(part);
        else
            return {};
    }
    return cur;
}

namespace GdbMiParser {

QString unescape(QStringView q, qsizetype *consumed)
{
    QString out;
    qsizetype i = 1; // skip opening quote
    QByteArray bytes; // gdb escapes UTF-8 bytes as octal
    auto flush = [&] {
        if (!bytes.isEmpty()) {
            out += QString::fromUtf8(bytes);
            bytes.clear();
        }
    };
    while (i < q.size()) {
        const QChar c = q.at(i);
        if (c == u'"') {
            ++i;
            break;
        }
        if (c == u'\\' && i + 1 < q.size()) {
            const QChar n = q.at(i + 1);
            i += 2;
            switch (n.unicode()) {
            case 'n': flush(); out += u'\n'; break;
            case 't': flush(); out += u'\t'; break;
            case 'r': flush(); out += u'\r'; break;
            case '"': flush(); out += u'"'; break;
            case '\\': flush(); out += u'\\'; break;
            default:
                if (n >= u'0' && n <= u'7') {
                    int v = n.digitValue();
                    for (int k = 0; k < 2 && i < q.size() && q.at(i) >= u'0' && q.at(i) <= u'7'; ++k, ++i)
                        v = v * 8 + q.at(i).digitValue();
                    bytes.append(char(v));
                } else {
                    flush();
                    out += n;
                }
            }
            continue;
        }
        flush();
        out += c;
        ++i;
    }
    flush();
    if (consumed)
        *consumed = i;
    return out;
}

QString escape(const QString &s)
{
    QString out = s;
    out.replace(u'\\', QStringLiteral("\\\\"));
    out.replace(u'"', QStringLiteral("\\\""));
    return u'"' + out + u'"';
}

MiRecord parse(const QString &line)
{
    MiRecord r;
    QStringView s(line);
    if (s.endsWith(u'\r'))
        s.chop(1);
    if (s.startsWith(u"(gdb)")) {
        r.kind = MiRecord::Kind::Prompt;
        return r;
    }
    qsizetype i = 0;
    while (i < s.size() && s.at(i).isDigit())
        ++i;
    if (i > 0)
        r.token = s.left(i).toInt();
    if (i >= s.size()) {
        r.text = line;
        return r;
    }
    const QChar marker = s.at(i);
    QStringView rest = s.mid(i + 1);
    switch (marker.unicode()) {
    case '^': r.kind = MiRecord::Kind::Result; break;
    case '*': r.kind = MiRecord::Kind::ExecAsync; break;
    case '+': r.kind = MiRecord::Kind::StatusAsync; break;
    case '=': r.kind = MiRecord::Kind::NotifyAsync; break;
    case '~': r.kind = MiRecord::Kind::Console; r.text = unescape(rest); return r;
    case '@': r.kind = MiRecord::Kind::Target; r.text = unescape(rest); return r;
    case '&': r.kind = MiRecord::Kind::Log; r.text = unescape(rest); return r;
    default:
        r.kind = MiRecord::Kind::Unknown;
        r.text = line;
        return r;
    }
    const qsizetype comma = rest.indexOf(u',');
    r.cls = (comma < 0 ? rest : rest.left(comma)).toString();
    if (comma >= 0) {
        Reader reader(rest.mid(comma + 1));
        r.results = reader.results();
    }
    return r;
}

} // namespace GdbMiParser
