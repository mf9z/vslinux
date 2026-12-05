#include "LiveAnalyzer.h"
#include "DiagnosticParser.h"

#include <QFileInfo>
#include <QProcess>

LiveAnalyzer &LiveAnalyzer::instance()
{
    static LiveAnalyzer a;
    return a;
}

LiveAnalyzer::LiveAnalyzer(QObject *parent)
    : QObject(parent)
{
}

void LiveAnalyzer::analyze(const QString &filePath, const QString &content, const QStringList &flags,
                           const QString &compiler)
{
    m_pending = {filePath, content, compiler, flags, true};
    if (m_proc) {
        // Supersede: kill the stale run; its finished handler launches the next.
        m_proc->kill();
        return;
    }
    launch();
}

void LiveAnalyzer::launch()
{
    if (!m_pending.valid)
        return;
    const Pending job = m_pending;
    m_pending.valid = false;

    const QFileInfo fi(job.file);
    const bool isC = fi.suffix() == u"c";
    const bool isHeader = !isC && fi.suffix().startsWith(u'h');
    QStringList args = job.flags;
    args << QStringLiteral("-fsyntax-only") << QStringLiteral("-fdiagnostics-color=never")
         << QStringLiteral("-fno-diagnostics-show-caret") << QStringLiteral("-fmax-errors=50")
         << QStringLiteral("-iquote") << fi.absolutePath() << QStringLiteral("-I") << fi.absolutePath();
    if (isHeader)
        args << QStringLiteral("-Wno-pragma-once-outside-header");
    args << QStringLiteral("-x") << (isC ? QStringLiteral("c") : QStringLiteral("c++")) << QStringLiteral("-");

    auto *proc = new QProcess(this);
    m_proc = proc;
    m_runningFile = job.file;
    proc->setProcessChannelMode(QProcess::MergedChannels);
    proc->setWorkingDirectory(fi.absolutePath());
    connect(proc, &QProcess::finished, this, [this, proc, file = job.file](int, QProcess::ExitStatus status) {
        const QByteArray out = proc->readAll();
        proc->deleteLater();
        m_proc = nullptr;
        if (status == QProcess::NormalExit && !m_pending.valid) {
            QVector<Diagnostic> diags;
            const auto lines = QString::fromUtf8(out).split(u'\n', Qt::SkipEmptyParts);
            for (const QString &l : lines) {
                auto d = DiagnosticParser::parseLine(l, QFileInfo(file).absolutePath(), file);
                if (!d || d->severity == Diagnostic::Severity::Note || d->file != file)
                    continue;
                d->live = true;
                diags.append(*d);
            }
            emit analyzed(file, diags);
        }
        launch();
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            proc->deleteLater();
            m_proc = nullptr;
        }
    });
    proc->start(job.compiler, args);
    proc->write(job.content.toUtf8());
    proc->closeWriteChannel();
}
