#include "BreakpointStore.h"

#include <algorithm>

BreakpointStore &BreakpointStore::instance()
{
    static BreakpointStore s;
    return s;
}

QVector<Breakpoint> BreakpointStore::all() const
{
    QVector<Breakpoint> out;
    for (auto it = m_bps.cbegin(); it != m_bps.cend(); ++it)
        for (const Breakpoint &b : it.value())
            out.append(b);
    std::sort(out.begin(), out.end(), [](const Breakpoint &a, const Breakpoint &b) {
        return a.file == b.file ? a.line < b.line : a.file < b.file;
    });
    return out;
}

QVector<Breakpoint> BreakpointStore::forFile(const QString &file) const
{
    QVector<Breakpoint> out;
    for (const Breakpoint &b : m_bps.value(file))
        out.append(b);
    return out;
}

bool BreakpointStore::has(const QString &file, int line) const
{
    auto it = m_bps.constFind(file);
    return it != m_bps.constEnd() && it->contains(line);
}

bool BreakpointStore::isEnabled(const QString &file, int line) const
{
    auto it = m_bps.constFind(file);
    return it != m_bps.constEnd() && it->value(line).enabled;
}

void BreakpointStore::toggle(const QString &file, int line)
{
    if (has(file, line))
        remove(file, line);
    else
        add(file, line);
}

void BreakpointStore::add(const QString &file, int line)
{
    if (has(file, line))
        return;
    m_bps[file].insert(line, Breakpoint{file, line, true, {}});
    emit changed(file);
}

void BreakpointStore::remove(const QString &file, int line)
{
    auto it = m_bps.find(file);
    if (it == m_bps.end() || !it->remove(line))
        return;
    if (it->isEmpty())
        m_bps.erase(it);
    emit changed(file);
}

void BreakpointStore::setEnabled(const QString &file, int line, bool enabled)
{
    auto it = m_bps.find(file);
    if (it == m_bps.end() || !it->contains(line))
        return;
    (*it)[line].enabled = enabled;
    emit changed(file);
}

void BreakpointStore::clear()
{
    m_bps.clear();
    emit cleared();
}

void BreakpointStore::replaceLines(const QString &file, const QVector<int> &lines)
{
    QHash<int, Breakpoint> old = m_bps.value(file);
    QHash<int, Breakpoint> fresh;
    // Keep enabled state for lines that survived; new lines default to enabled.
    QVector<Breakpoint> oldList(old.begin(), old.end());
    std::sort(oldList.begin(), oldList.end(), [](auto &a, auto &b) { return a.line < b.line; });
    QVector<int> sorted = lines;
    std::sort(sorted.begin(), sorted.end());
    for (int i = 0; i < sorted.size(); ++i) {
        Breakpoint b{file, sorted[i], true, {}};
        if (i < oldList.size()) {
            b.enabled = oldList[i].enabled;
            b.condition = oldList[i].condition;
        }
        fresh.insert(b.line, b);
    }
    if (fresh.keys() == old.keys())
        return;
    if (fresh.isEmpty())
        m_bps.remove(file);
    else
        m_bps.insert(file, fresh);
    emit changed(file);
}

QStringList BreakpointStore::serialize() const
{
    QStringList out;
    for (const Breakpoint &b : all())
        out << QStringLiteral("%1|%2|%3").arg(b.enabled ? 1 : 0).arg(b.line).arg(b.file);
    return out;
}

void BreakpointStore::deserialize(const QStringList &entries)
{
    m_bps.clear();
    for (const QString &e : entries) {
        const QStringList parts = e.split(u'|');
        if (parts.size() < 3)
            continue;
        Breakpoint b;
        b.enabled = parts[0] == u"1";
        b.line = parts[1].toInt();
        b.file = parts.mid(2).join(u'|');
        if (b.line > 0)
            m_bps[b.file].insert(b.line, b);
    }
    emit cleared();
}
