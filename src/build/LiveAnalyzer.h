#pragma once

#include "Diagnostic.h"

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVector>

class QProcess;

// Background "IntelliSense" error checking: pipes the unsaved buffer through
// `g++ -fsyntax-only` with the owning project's flags and reports diagnostics
// for that file. Only one analysis runs at a time; newer requests supersede
// older ones, so typing never queues up work.
class LiveAnalyzer : public QObject
{
    Q_OBJECT
public:
    static LiveAnalyzer &instance();

    void analyze(const QString &filePath, const QString &content, const QStringList &flags,
                 const QString &compiler);

signals:
    void analyzed(const QString &filePath, const QVector<Diagnostic> &diagnostics);

private:
    explicit LiveAnalyzer(QObject *parent = nullptr);
    void launch();

    struct Pending
    {
        QString file, content, compiler;
        QStringList flags;
        bool valid = false;
    } m_pending;
    QPointer<QProcess> m_proc;
    QString m_runningFile;
};
