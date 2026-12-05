#pragma once

#include <QHash>
#include <QListWidget>
#include <QPointer>

class QPlainTextEdit;

// IntelliSense-style completion list. It never takes focus: the editor keeps
// the keyboard and forwards navigation keys while the list is visible.
class Completer : public QListWidget
{
    Q_OBJECT
public:
    enum class Kind { Keyword, Function, Type, Macro, Variable, Snippet };

    explicit Completer(QPlainTextEdit *editor);

    // Rebuilds the document word index (cheap, runs on idle).
    void indexDocument(const QString &text);
    // Shows the list for the given prefix; returns false if nothing matches.
    bool showFor(const QString &prefix, const QRect &cursorRect, bool explicitInvoke);
    bool handleKey(QKeyEvent *e); // true when the key was consumed
    QString prefix() const { return m_prefix; }

signals:
    void accepted(const QString &word, const QString &prefix);

private:
    void accept();
    struct Entry
    {
        QString word;
        Kind kind;
    };
    QPlainTextEdit *m_editor;
    QHash<QString, Kind> m_docWords;
    QString m_prefix;
};
