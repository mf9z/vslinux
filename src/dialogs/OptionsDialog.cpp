#include "OptionsDialog.h"

#include "ThemeEditorPage.h"
#include "build/Runner.h"
#include "core/Settings.h"
#include "core/Updater.h"
#include "core/ThemeManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QThread>
#include <QTreeWidget>
#include <QVBoxLayout>

OptionsDialog::OptionsDialog(QWidget *parent, const QString &initialPage)
    : QDialog(parent)
{
    setWindowTitle(tr("Options"));
    resize(980, 640);
    auto *v = new QVBoxLayout(this);
    auto *split = new QSplitter(this);
    v->addWidget(split, 1);

    auto *left = new QWidget(split);
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    m_search = new QLineEdit(left);
    m_search->setPlaceholderText(tr("Search Options (Ctrl+E)"));
    m_search->setClearButtonEnabled(true);
    lv->addWidget(m_search);
    m_tree = new QTreeWidget(left);
    m_tree->setObjectName(QStringLiteral("OptionsTree"));
    m_tree->setHeaderHidden(true);
    m_tree->setMinimumWidth(220);
    lv->addWidget(m_tree, 1);
    m_stack = new QStackedWidget(split);
    split->addWidget(left);
    split->addWidget(m_stack);
    split->setStretchFactor(1, 1);
    split->setSizes({250, 730});

    // ------------------------------------------------ Environment
    {
        QFormLayout *f = formPage(QStringLiteral("Environment/General"), tr("General"));
        bindCombo(f, tr("Color theme:"), QStringLiteral("env/theme"), ThemeManager::instance().themeNames());
        bindCheck(f, tr("Use custom title bar with integrated menu (restart required)"), QStringLiteral("env/customTitleBar"));
        bindCheck(f, tr("Show start window on startup"), QStringLiteral("env/showStartWindow"));
        bindCheck(f, tr("Reopen documents on solution load"), QStringLiteral("env/restoreSession"));
        bindCheck(f, tr("Show status bar"), QStringLiteral("env/statusBar"));
        bindSpin(f, tr("UI font size (pt, 0 = system):"), QStringLiteral("env/uiFontSize"), 0, 20, tr("System"));
        bindCheck(f, tr("Check for updates automatically"), QStringLiteral("env/checkUpdates"));
        bindCheck(f, tr("Download and install updates in the background"), QStringLiteral("env/autoInstallUpdates"));
        auto *version = new QLabel(tr("%1 (%2)%3")
                                       .arg(QStringLiteral(VSL_VERSION), Updater::buildCommit().left(7),
                                            Updater::builtIn() ? QString()
                                                               : tr(". Automatic updates need an install made by scripts/install.sh")));
        version->setWordWrap(true);
        f->addRow(tr("Version:"), version);
        auto *reset = new QPushButton(tr("Reset Window Layout"));
        reset->setToolTip(tr("Restores the default tool window layout the next time Visual Studio Linux starts."));
        connect(reset, &QPushButton::clicked, this, [reset] {
            Settings::instance().raw().remove(QStringLiteral("window/state"));
            Settings::instance().raw().remove(QStringLiteral("window/debugState"));
            reset->setEnabled(false);
            reset->setText(QObject::tr("Layout will be reset on restart"));
        });
        f->addRow(QString(), reset);
    }
    {
        m_themes = new ThemeEditorPage;
        addPage(QStringLiteral("Environment/Themes"), tr("Themes"), m_themes);
    }
    {
        QFormLayout *f = formPage(QStringLiteral("Environment/Fonts and Colors"), tr("Fonts and Colors"));
        auto *font = new QFontComboBox;
        font->setFontFilters(QFontComboBox::MonospacedFonts);
        const QString fam = Settings::str(QStringLiteral("editor/fontFamily"));
        font->setCurrentFont(QFont(fam.isEmpty() ? Settings::defaultMonospaceFont() : fam));
        f->addRow(tr("Text Editor font:"), font);
        m_savers.push_back([font] { Settings::set(QStringLiteral("editor/fontFamily"), font->currentFont().family()); });
        bindSpin(f, tr("Size:"), QStringLiteral("editor/fontSize"), 6, 48);
        auto *sample = new QLabel(QStringLiteral("int main() { return 0; } // 0O 1lI"));
        sample->setFrameShape(QFrame::StyledPanel);
        sample->setMinimumHeight(48);
        sample->setAlignment(Qt::AlignCenter);
        auto updateSample = [sample, font] {
            QFont fnt = font->currentFont();
            fnt.setPointSize(Settings::integer(QStringLiteral("editor/fontSize")));
            sample->setFont(fnt);
        };
        connect(font, &QFontComboBox::currentFontChanged, sample, updateSample);
        updateSample();
        f->addRow(tr("Sample:"), sample);
        auto *link = new QPushButton(tr("Edit colors in Environment > Themes..."));
        link->setObjectName(QStringLiteral("LinkButton"));
        connect(link, &QPushButton::clicked, this, [this] {
            for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
                if ((*it)->data(0, Qt::UserRole + 1).toString() == u"Environment/Themes")
                    m_tree->setCurrentItem(*it);
        });
        f->addRow(QString(), link);
    }
    // ------------------------------------------------ Text Editor
    {
        QFormLayout *f = formPage(QStringLiteral("Text Editor/General"), tr("General"));
        bindCheck(f, tr("Line numbers"), QStringLiteral("editor/lineNumbers"));
        bindCheck(f, tr("Word wrap"), QStringLiteral("editor/wordWrap"));
        bindCheck(f, tr("Highlight current line"), QStringLiteral("editor/highlightCurrentLine"));
        bindCheck(f, tr("Highlight references to symbol under cursor"), QStringLiteral("editor/highlightWord"));
        bindCheck(f, tr("View whitespace"), QStringLiteral("editor/showWhitespace"));
        bindCheck(f, tr("Show structure guide lines"), QStringLiteral("editor/indentGuides"));
        bindCheck(f, tr("Enable outlining (code folding)"), QStringLiteral("editor/codeFolding"));
        bindCheck(f, tr("Show navigation bar"), QStringLiteral("editor/navigationBar"));
        bindCheck(f, tr("Automatic brace completion"), QStringLiteral("editor/autoBrace"));
    }
    {
        QFormLayout *f = formPage(QStringLiteral("Text Editor/C∕C++/Tabs"), tr("Tabs"));
        bindSpin(f, tr("Tab size:"), QStringLiteral("editor/tabSize"), 1, 16);
        bindCombo(f, tr("Indentation:"), QStringLiteral("editor/insertSpaces"), {tr("Insert spaces"), tr("Keep tabs")},
                  {QStringLiteral("true"), QStringLiteral("false")});
    }
    {
        QFormLayout *f = formPage(QStringLiteral("Text Editor/C∕C++/IntelliSense"), tr("IntelliSense"));
        bindCheck(f, tr("Show member list / completion automatically"), QStringLiteral("editor/completion"));
        bindCheck(f, tr("Enable live error squiggles (g++ -fsyntax-only)"), QStringLiteral("editor/liveDiagnostics"));
        bindSpin(f, tr("Squiggle analysis delay (ms):"), QStringLiteral("editor/liveDiagnosticsDelay"), 200, 10000);
        auto *note = new QLabel(tr("Live diagnostics run GCC in the background on the unsaved buffer, using the include "
                                   "paths and defines of the owning project. Newer requests cancel older ones."));
        note->setWordWrap(true);
        note->setObjectName(QStringLiteral("MutedLabel"));
        f->addRow(note);
    }
    // ------------------------------------------------ Projects and Solutions
    {
        QFormLayout *f = formPage(QStringLiteral("Projects and Solutions/General"), tr("General"));
        bindLine(f, tr("Projects location:"), QStringLiteral("env/projectsLocation"), {}, false, true);
        bindCheck(f, tr("Save all changes before building"), QStringLiteral("editor/autoSaveOnBuild"));
    }
    // ------------------------------------------------ Build
    {
        QFormLayout *f = formPage(QStringLiteral("Build/GCC Toolchain"), tr("GCC Toolchain"));
        bindLine(f, tr("C compiler:"), QStringLiteral("build/cc"), QStringLiteral("gcc"), true);
        bindLine(f, tr("C++ compiler:"), QStringLiteral("build/cxx"), QStringLiteral("g++"), true);
        bindLine(f, tr("Archiver:"), QStringLiteral("build/ar"), QStringLiteral("ar"), true);
        bindSpin(f, tr("Maximum parallel compilations:"), QStringLiteral("build/jobs"), 0, 256,
                 tr("Auto (%1)").arg(QThread::idealThreadCount()));
        bindLine(f, tr("Additional flags for every build:"), QStringLiteral("build/extraFlags"), QStringLiteral("-pipe"));
        bindCombo(f, tr("Build output verbosity:"), QStringLiteral("build/verbosity"),
                  {tr("Minimal"), tr("Normal"), tr("Detailed (show command lines)")},
                  {QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2")});
    }
    // ------------------------------------------------ Debugging
    {
        QFormLayout *f = formPage(QStringLiteral("Debugging/General"), tr("General"));
        bindLine(f, tr("GDB executable:"), QStringLiteral("debug/gdb"), QStringLiteral("gdb"), true);
        const QString detected = Runner::terminalCommand().value(0);
        bindLine(f, tr("Terminal emulator:"), QStringLiteral("debug/terminal"),
                 tr("auto (detected: %1)").arg(detected.isEmpty() ? tr("none") : detected));
        bindCheck(f, tr("Use an external console window for console apps"), QStringLiteral("debug/externalConsole"));
        bindCheck(f, tr("Automatically close the console when debugging stops"), QStringLiteral("debug/closeConsoleOnExit"));
        bindCheck(f, tr("Break at main() when debugging starts"), QStringLiteral("debug/breakOnEntry"));
        bindCheck(f, tr("Enable GDB pretty printers for STL types"), QStringLiteral("debug/prettyPrinting"));
    }

    m_tree->expandAll();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    v->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &OptionsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &OptionsDialog::reject);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *cur) {
        if (!cur)
            return;
        if (cur->childCount() && cur->data(0, Qt::UserRole).toInt() < 0)
            cur = cur->child(0);
        const int idx = cur->data(0, Qt::UserRole).toInt();
        if (idx >= 0)
            m_stack->setCurrentIndex(idx);
    });
    connect(m_search, &QLineEdit::textChanged, this, &OptionsDialog::filterTree);

    const QString want = initialPage.isEmpty() ? QStringLiteral("Environment/General") : initialPage;
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
        if ((*it)->data(0, Qt::UserRole + 1).toString() == want)
            m_tree->setCurrentItem(*it);
}

QWidget *OptionsDialog::addPage(const QString &path, const QString &title, QWidget *content)
{
    const QStringList parts = path.split(u'/');
    QTreeWidgetItem *parent = nullptr;
    QString soFar;
    for (int i = 0; i < parts.size(); ++i) {
        soFar += (i ? QStringLiteral("/") : QString()) + parts[i];
        QTreeWidgetItem *found = nullptr;
        const int n = parent ? parent->childCount() : m_tree->topLevelItemCount();
        for (int c = 0; c < n; ++c) {
            QTreeWidgetItem *ch = parent ? parent->child(c) : m_tree->topLevelItem(c);
            if (ch->text(0) == parts[i]) {
                found = ch;
                break;
            }
        }
        if (!found) {
            found = parent ? new QTreeWidgetItem(parent, {parts[i]}) : new QTreeWidgetItem(m_tree, {parts[i]});
            found->setData(0, Qt::UserRole, -1);
            found->setData(0, Qt::UserRole + 1, soFar);
        }
        parent = found;
    }
    auto *page = new QWidget;
    auto *pv = new QVBoxLayout(page);
    pv->setContentsMargins(16, 4, 8, 4);
    auto *heading = new QLabel(title, page);
    QFont hf = heading->font();
    hf.setPointSizeF(hf.pointSizeF() + 3);
    heading->setFont(hf);
    pv->addWidget(heading);
    if (content)
        pv->addWidget(content, 1);
    const int idx = m_stack->addWidget(page);
    parent->setData(0, Qt::UserRole, idx);
    // Keywords for the search box: page title plus every label on it.
    page->setProperty("searchText", title);
    return page;
}

QFormLayout *OptionsDialog::formPage(const QString &path, const QString &title)
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *inner = new QWidget;
    auto *form = new QFormLayout(inner);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(8);
    scroll->setWidget(inner);
    addPage(path, title, scroll);
    return form;
}

namespace {

void appendSearch(QFormLayout *f, const QString &label)
{
    // Stored on the form's widget; filterTree() searches the page's children.
    QWidget *w = f->parentWidget();
    w->setProperty("labels", QString(w->property("labels").toString() + u'\n' + label));
}

} // namespace

void OptionsDialog::bindCheck(QFormLayout *f, const QString &label, const QString &key)
{
    auto *cb = new QCheckBox(label);
    cb->setChecked(Settings::flag(key));
    f->addRow(cb);
    appendSearch(f, label);
    m_savers.push_back([cb, key] { Settings::set(key, cb->isChecked()); });
}

void OptionsDialog::bindLine(QFormLayout *f, const QString &label, const QString &key, const QString &placeholder,
                             bool browseFile, bool browseDir)
{
    auto *le = new QLineEdit(Settings::str(key));
    le->setPlaceholderText(placeholder);
    if (browseFile || browseDir) {
        auto *row = new QWidget;
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(le, 1);
        auto *b = new QPushButton(QStringLiteral("..."));
        b->setMaximumWidth(34);
        h->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, le, browseDir] {
            const QString p = browseDir ? QFileDialog::getExistingDirectory(this, QString(), le->text())
                                        : QFileDialog::getOpenFileName(this, QString(), QStringLiteral("/usr/bin"));
            if (!p.isEmpty())
                le->setText(p);
        });
        f->addRow(label, row);
    } else {
        f->addRow(label, le);
    }
    appendSearch(f, label);
    m_savers.push_back([le, key] { Settings::set(key, le->text().trimmed()); });
}

void OptionsDialog::bindSpin(QFormLayout *f, const QString &label, const QString &key, int min, int max,
                             const QString &special)
{
    auto *sb = new QSpinBox;
    sb->setRange(min, max);
    sb->setValue(Settings::integer(key));
    if (!special.isEmpty())
        sb->setSpecialValueText(special);
    sb->setMaximumWidth(160);
    f->addRow(label, sb);
    appendSearch(f, label);
    m_savers.push_back([sb, key] { Settings::set(key, sb->value()); });
}

void OptionsDialog::bindCombo(QFormLayout *f, const QString &label, const QString &key, const QStringList &items,
                              const QStringList &values)
{
    auto *cb = new QComboBox;
    cb->addItems(items);
    const QStringList vals = values.isEmpty() ? items : values;
    const QString cur = Settings::instance().value(key).toString();
    cb->setCurrentIndex(qMax(0, vals.indexOf(cur)));
    cb->setMaximumWidth(320);
    f->addRow(label, cb);
    appendSearch(f, label);
    m_savers.push_back([cb, key, vals] {
        const QString v = vals.value(cb->currentIndex());
        if (v == u"true" || v == u"false")
            Settings::set(key, v == u"true");
        else if (bool ok = false; v.toInt(&ok), ok)
            Settings::set(key, v.toInt());
        else
            Settings::set(key, v);
    });
}

void OptionsDialog::filterTree(const QString &text)
{
    // A leaf matches if its path or any label on its page contains the text.
    std::function<bool(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *it) -> bool {
        bool any = false;
        for (int i = 0; i < it->childCount(); ++i)
            any |= visit(it->child(i));
        bool self = text.isEmpty() || it->text(0).contains(text, Qt::CaseInsensitive);
        const int idx = it->data(0, Qt::UserRole).toInt();
        if (!self && idx >= 0) {
            const QWidget *page = m_stack->widget(idx);
            for (const QWidget *w : page->findChildren<QWidget *>())
                if (w->property("labels").toString().contains(text, Qt::CaseInsensitive)) {
                    self = true;
                    break;
                }
        }
        it->setHidden(!(self || any));
        return self || any;
    };
    QTreeWidgetItem *firstVisible = nullptr;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        visit(m_tree->topLevelItem(i));
    for (QTreeWidgetItemIterator it(m_tree, QTreeWidgetItemIterator::NotHidden); *it; ++it)
        if ((*it)->childCount() == 0) {
            firstVisible = *it;
            break;
        }
    m_tree->expandAll();
    if (firstVisible && !text.isEmpty())
        m_tree->setCurrentItem(firstVisible);
}

void OptionsDialog::accept()
{
    // The theme combo on the General page and the Themes page both pick a
    // theme; the Themes page wins if it was changed there.
    const QString before = Settings::str(QStringLiteral("env/theme"));
    for (const auto &save : m_savers)
        save();
    const QString comboTheme = Settings::str(QStringLiteral("env/theme"));
    QString err;
    if (comboTheme != before) {
        m_themes->revert();
        ThemeManager::instance().setTheme(comboTheme);
    } else if (!m_themes->apply(&err)) {
        QMessageBox::warning(this, windowTitle(), err);
        return;
    }
    QDialog::accept();
}

void OptionsDialog::reject()
{
    m_themes->revert();
    QDialog::reject();
}
