#include "AboutDialog.h"

#include "core/Settings.h"
#include "core/Updater.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

QString toolVersion(const QString &program)
{
    QProcess p;
    p.start(program, {QStringLiteral("--version")});
    if (!p.waitForFinished(2000))
        return QObject::tr("not found");
    const QString first = QString::fromLocal8Bit(p.readAllStandardOutput()).section(u'\n', 0, 0).trimmed();
    return first.isEmpty() ? QObject::tr("not found") : first;
}

} // namespace

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("About Visual Studio Linux"));
    resize(620, 360);
    auto *v = new QVBoxLayout(this);
    auto *h = new QHBoxLayout;
    auto *logo = new QLabel(this);
    logo->setPixmap(QIcon(QStringLiteral(":/icons/app/vslinux.svg")).pixmap(96, 96));
    h->addWidget(logo, 0, Qt::AlignTop);
    auto *text = new QLabel(this);
    text->setTextFormat(Qt::RichText);
    text->setOpenExternalLinks(true);
    text->setWordWrap(true);
    text->setText(tr("<h2>Visual Studio Linux</h2>"
                     "<p>Version %1 (commit %5)</p>"
                     "<p>A Visual Studio 2022 style C/C++ IDE for Linux, powered by GCC and GDB.</p>"
                     "<p><b>Toolchain</b><br>Compiler: %2<br>Debugger: %3<br>Qt: %4</p>"
                     "<p>Licensed under the MIT License. Visual Studio Linux is an independent project and is not "
                     "affiliated with or endorsed by Microsoft. Visual Studio is a trademark of Microsoft Corporation.</p>")
                      .arg(QStringLiteral(VSL_VERSION), toolVersion(Settings::str(QStringLiteral("build/cxx"))).toHtmlEscaped(),
                           toolVersion(Settings::str(QStringLiteral("debug/gdb"))).toHtmlEscaped(), QString::fromLatin1(qVersion()),
                           Updater::buildCommit().isEmpty() ? tr("unknown") : Updater::buildCommit().left(7)));
    h->addWidget(text, 1);
    v->addLayout(h, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    v->addWidget(buttons);
}
