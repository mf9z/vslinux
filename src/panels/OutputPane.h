#pragma once

#include <QHash>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QPlainTextEdit;
class QTextDocument;

// "Output" tool window with multiple sources (Build, Debug, ...). Appends are
// batched and flushed on a short timer so a chatty build never stalls the UI.
class OutputPane : public QWidget
{
    Q_OBJECT
public:
    explicit OutputPane(QWidget *parent = nullptr);

    void append(const QString &source, const QString &text, bool newline = true);
    void clear(const QString &source);
    void show(const QString &source);

signals:
    void navigateRequested(const QString &file, int line, int column);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QTextDocument *document(const QString &source);
    void flush();

    QComboBox *m_source;
    QPlainTextEdit *m_view;
    QHash<QString, QTextDocument *> m_docs;
    QHash<QString, QString> m_pending;
    QTimer m_flushTimer;
};
