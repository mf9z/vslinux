#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QVector>

struct Breakpoint
{
    QString file;
    int line = 0; // 1-based
    bool enabled = true;
    QString condition;
};

// Single source of truth for breakpoints, shared by editors (glyph margin),
// the Breakpoints window and the debugger. Persisted per solution.
class BreakpointStore : public QObject
{
    Q_OBJECT
public:
    static BreakpointStore &instance();

    QVector<Breakpoint> all() const;
    QVector<Breakpoint> forFile(const QString &file) const;
    bool has(const QString &file, int line) const;
    bool isEnabled(const QString &file, int line) const;

    void toggle(const QString &file, int line);
    void add(const QString &file, int line);
    void remove(const QString &file, int line);
    void setEnabled(const QString &file, int line, bool enabled);
    void clear();
    // Editors call this when lines move so breakpoints follow the code.
    void replaceLines(const QString &file, const QVector<int> &lines);

    QStringList serialize() const;
    void deserialize(const QStringList &entries);

signals:
    void changed(const QString &file);
    void cleared();

private:
    BreakpointStore() = default;
    QHash<QString, QHash<int, Breakpoint>> m_bps;
};
