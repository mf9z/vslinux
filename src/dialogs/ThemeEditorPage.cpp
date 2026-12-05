#include "ThemeEditorPage.h"

#include "core/IconProvider.h"
#include "core/Settings.h"
#include "core/ThemeManager.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

enum Column { ColName, ColColor, ColBold, ColItalic };
constexpr int RoleKey = Qt::UserRole + 1;

QPixmap swatch(const QColor &c, int w = 28, int h = 14)
{
    QPixmap pm(w, h);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    // Checkerboard so translucent colours are visible.
    for (int y = 0; y < h; y += 4)
        for (int x = 0; x < w; x += 4)
            p.fillRect(x, y, 4, 4, ((x + y) / 4) % 2 ? QColor(200, 200, 200) : QColor(255, 255, 255));
    p.fillRect(pm.rect(), c);
    p.setPen(QColor(0, 0, 0, 120));
    p.drawRect(pm.rect().adjusted(0, 0, -1, -1));
    return pm;
}

bool isSyntaxRole(const QString &key)
{
    return key.startsWith(u"syntax.");
}

} // namespace

// ---------------------------------------------------------------- preview

ThemePreview::ThemePreview(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("ThemePreview"));
    setMinimumSize(360, 220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void ThemePreview::setTheme(const Theme &t)
{
    m_theme = t;
    update();
}

void ThemePreview::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const Theme &t = m_theme;
    auto c = [&](const char *role) { return t.color(QString::fromLatin1(role)); };
    const QRect r = rect().adjusted(0, 0, -1, -1);
    QFont ui = font();
    ui.setPointSizeF(qMax(7.0, ui.pointSizeF() - 1));
    QFont mono(Settings::defaultMonospaceFont());
    mono.setPointSizeF(ui.pointSizeF());
    p.setFont(ui);
    const QFontMetrics fm(ui);
    const int lh = fm.height() + 2;

    p.fillRect(r, c("window"));
    // Title bar + menu
    const QRect title(r.left(), r.top(), r.width(), lh + 6);
    p.fillRect(title, c("titleBar"));
    p.fillRect(QRect(title.left() + 6, title.top() + 4, lh - 2, lh - 2), c("accent"));
    p.setPen(c("menuBarText"));
    int x = title.left() + 6 + lh + 4;
    for (const char *m : {"File", "Edit", "View", "Project", "Build", "Debug", "Tools", "Help"}) {
        p.drawText(QPoint(x, title.top() + 3 + fm.ascent() + 2), QString::fromLatin1(m));
        x += fm.horizontalAdvance(QString::fromLatin1(m)) + 10;
    }
    // Search box
    const QRect search(x + 8, title.top() + 4, qMin(120, r.right() - x - 20), lh - 2);
    if (search.width() > 30) {
        p.fillRect(search, c("input"));
        p.setPen(c("inputBorder"));
        p.drawRect(search);
        p.setPen(c("textDisabled"));
        p.drawText(search.adjusted(4, 0, 0, 0), Qt::AlignVCenter, QStringLiteral("Search"));
    }
    // Toolbar
    const QRect tool(r.left(), title.bottom() + 1, r.width(), lh + 4);
    p.fillRect(tool, c("toolbar"));
    for (int i = 0; i < 6; ++i)
        p.fillRect(QRect(tool.left() + 8 + i * (lh + 2), tool.top() + 4, lh - 6, lh - 6), c("icon"));
    const QRect start(tool.left() + 8 + 7 * (lh + 2), tool.top() + 2, 110, lh);
    p.fillRect(start, c("toolbarHover"));
    p.setPen(QColor(0x3c, 0xb3, 0x71));
    p.setBrush(QColor(0x3c, 0xb3, 0x71));
    QPolygon tri;
    tri << QPoint(start.left() + 6, start.top() + 4) << QPoint(start.left() + 6, start.bottom() - 4)
        << QPoint(start.left() + 13, start.center().y());
    p.drawPolygon(tri);
    p.setBrush(Qt::NoBrush);
    p.setPen(c("text"));
    p.drawText(start.adjusted(18, 0, 0, 0), Qt::AlignVCenter, QStringLiteral("Local GDB Debugger"));

    // Status bar
    const QRect status(r.left(), r.bottom() - lh - 2, r.width(), lh + 3);
    p.fillRect(status, c("statusBar"));
    p.setPen(c("statusBarText"));
    p.drawText(status.adjusted(8, 0, -8, 0), Qt::AlignVCenter, QStringLiteral("Ready"));
    p.drawText(status.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignRight, QStringLiteral("Ln 4   Ch 12"));

    const QRect body(r.left() + 4, tool.bottom() + 4, r.width() - 8, status.top() - tool.bottom() - 8);
    // Solution explorer on the right
    const int seW = qMin(150, body.width() / 3);
    const QRect se(body.right() - seW, body.top(), seW, body.height());
    p.fillRect(se, c("panel"));
    const QRect seHead(se.left(), se.top(), se.width(), lh + 2);
    p.fillRect(seHead, c("panelHeader"));
    p.fillRect(QRect(seHead.left(), seHead.top(), seHead.width(), 2), c("panelHeaderActive"));
    p.setPen(c("panelHeaderActiveText"));
    p.drawText(seHead.adjusted(6, 0, 0, 0), Qt::AlignVCenter, QStringLiteral("Solution Explorer"));
    int y = seHead.bottom() + 4;
    const struct
    {
        int indent;
        const char *text;
        bool sel;
    } tree[] = {{0, "Solution 'Demo'", false}, {1, "Demo", false}, {2, "Header Files", false},
                {2, "Source Files", false},     {3, "main.cpp", true}, {3, "util.cpp", false}};
    for (const auto &n : tree) {
        if (y + lh > se.bottom())
            break;
        const QRect row(se.left() + 1, y, se.width() - 2, lh);
        if (n.sel)
            p.fillRect(row, c("listSelectionActive"));
        p.setPen(n.sel ? c("listSelectionText") : c("panelText"));
        p.drawText(row.adjusted(6 + n.indent * 10, 0, 0, 0), Qt::AlignVCenter, QString::fromLatin1(n.text));
        y += lh;
    }
    p.setPen(c("border"));
    p.drawRect(se);

    // Document tabs + editor
    const QRect docs(body.left(), body.top(), se.left() - body.left() - 4, body.height());
    const QRect tabs(docs.left(), docs.top(), docs.width(), lh + 4);
    p.fillRect(tabs, c("tabStrip"));
    const QRect tab1(tabs.left(), tabs.top(), 90, tabs.height());
    p.fillRect(tab1, c("tabActive"));
    p.fillRect(QRect(tab1.left(), tab1.top(), tab1.width(), 2), c("tabAccent"));
    p.setPen(c("tabActiveText"));
    p.drawText(tab1.adjusted(8, 0, 0, 0), Qt::AlignVCenter, QStringLiteral("main.cpp"));
    const QRect tab2(tab1.right() + 1, tabs.top(), 80, tabs.height());
    p.fillRect(tab2, c("tab"));
    p.setPen(c("tabText"));
    p.drawText(tab2.adjusted(8, 0, 0, 0), Qt::AlignVCenter, QStringLiteral("util.cpp"));

    const QRect ed(docs.left(), tabs.bottom() + 1, docs.width(), docs.bottom() - tabs.bottom() - 1);
    p.fillRect(ed, c("editor.background"));
    const int gutterW = 34;
    p.fillRect(QRect(ed.left(), ed.top(), gutterW, ed.height()), c("editor.gutter"));
    p.setFont(mono);
    const QFontMetrics mfm(mono);
    const int mlh = mfm.height() + 1;

    using Span = std::pair<const char *, const char *>; // role, text
    const QList<QList<Span>> code = {
        {{"syntax.preprocessor", "#include "}, {"syntax.includePath", "<iostream>"}},
        {},
        {{"syntax.comment", "// Entry point"}},
        {{"syntax.keyword", "int "}, {"syntax.function", "main"}, {"syntax.operator", "()"}},
        {{"syntax.operator", "{"}},
        {{"syntax.plain", "    "}, {"syntax.keyword", "const "}, {"syntax.type", "std::string "},
         {"syntax.plain", "name "}, {"syntax.operator", "= "}, {"syntax.string", "\"Linux\""}, {"syntax.operator", ";"}},
        {{"syntax.plain", "    "}, {"syntax.control", "for "}, {"syntax.operator", "("}, {"syntax.keyword", "int "},
         {"syntax.plain", "i "}, {"syntax.operator", "= "}, {"syntax.number", "0"}, {"syntax.operator", "; "},
         {"syntax.plain", "i "}, {"syntax.operator", "< "}, {"syntax.number", "3"}, {"syntax.operator", "; ++"},
         {"syntax.plain", "i"}, {"syntax.operator", ")"}},
        {{"syntax.plain", "        "}, {"syntax.namespace", "std"}, {"syntax.operator", "::"},
         {"syntax.plain", "cout "}, {"syntax.operator", "<< "}, {"syntax.plain", "name "}, {"syntax.operator", "<< "},
         {"syntax.char", "'\\n'"}, {"syntax.operator", ";"}},
        {{"syntax.plain", "    "}, {"syntax.control", "return "}, {"syntax.macro", "EXIT_SUCCESS"}, {"syntax.operator", ";"}},
        {{"syntax.operator", "}"}},
    };
    y = ed.top() + 4;
    const int currentLine = 3;
    for (int i = 0; i < code.size() && y + mlh <= ed.bottom(); ++i) {
        const QRect line(ed.left() + gutterW, y, ed.width() - gutterW, mlh);
        if (i == currentLine) {
            p.setPen(c("editor.currentLineBorder"));
            p.setBrush(c("editor.currentLine"));
            p.drawRect(line.adjusted(0, 0, -1, -1));
            p.setBrush(Qt::NoBrush);
        }
        if (i == 6) {
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(c("editor.breakpoint"));
            p.drawEllipse(QPoint(ed.left() + 7, y + mlh / 2), 4, 4);
            p.setBrush(Qt::NoBrush);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.fillRect(line, c("editor.breakpointLine"));
        }
        p.setPen(i == currentLine ? c("editor.lineNumberActive") : c("editor.lineNumber"));
        p.drawText(QRect(ed.left(), y, gutterW - 6, mlh), Qt::AlignRight | Qt::AlignVCenter, QString::number(i + 1));
        int cx = line.left() + 6;
        for (const Span &s : code[i]) {
            const ThemeColor tc = t.entry(QString::fromLatin1(s.first));
            QFont f = mono;
            f.setBold(tc.bold);
            f.setItalic(tc.italic);
            p.setFont(f);
            p.setPen(tc.color.isValid() ? tc.color : c("editor.text"));
            const QString txt = QString::fromLatin1(s.second);
            p.drawText(QPoint(cx, y + mfm.ascent()), txt);
            cx += QFontMetrics(f).horizontalAdvance(txt);
        }
        p.setFont(mono);
        y += mlh;
    }
    // A warning squiggle so the squiggle colours are previewable.
    {
        const int sy = ed.top() + 4 + 8 * mlh + mlh - 2;
        if (sy < ed.bottom()) {
            QPainterPath path;
            const int sx = ed.left() + gutterW + 6 + mfm.horizontalAdvance(QStringLiteral("    return "));
            const int w = mfm.horizontalAdvance(QStringLiteral("EXIT_SUCCESS"));
            path.moveTo(sx, sy);
            for (int i = 0; i * 2 < w; ++i)
                path.lineTo(sx + i * 2 + 2, sy + ((i % 2) ? 0 : 2));
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(c("editor.warningSquiggle"), 1));
            p.drawPath(path);
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(c("border"));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r);
}

// ---------------------------------------------------------------- page

ThemeEditorPage::ThemeEditorPage(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);

    auto *top = new QHBoxLayout;
    // ---- theme list
    auto *listCol = new QVBoxLayout;
    auto *lbl = new QLabel(tr("Color theme:"), this);
    listCol->addWidget(lbl);
    m_list = new QListWidget(this);
    m_list->setMaximumWidth(220);
    m_list->setMinimumWidth(170);
    listCol->addWidget(m_list, 1);
    auto *btnGrid = new QHBoxLayout;
    btnGrid->setSpacing(2);
    auto mk = [this](const QString &icon, const QString &tip) {
        auto *b = new QToolButton(this);
        IconProvider::bind(b, icon);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        return b;
    };
    QToolButton *dup = mk(QStringLiteral("add"), tr("New theme from selected (duplicate)"));
    QToolButton *ren = mk(QStringLiteral("rename"), tr("Rename theme"));
    QToolButton *del = mk(QStringLiteral("delete"), tr("Delete theme"));
    QToolButton *imp = mk(QStringLiteral("import"), tr("Import theme..."));
    QToolButton *exp = mk(QStringLiteral("export"), tr("Export theme..."));
    for (QToolButton *b : {dup, ren, del, imp, exp})
        btnGrid->addWidget(b);
    btnGrid->addStretch();
    listCol->addLayout(btnGrid);
    top->addLayout(listCol);

    // ---- preview
    auto *prevCol = new QVBoxLayout;
    m_info = new QLabel(this);
    m_info->setObjectName(QStringLiteral("MutedLabel"));
    m_info->setWordWrap(true);
    prevCol->addWidget(m_info);
    m_preview = new ThemePreview(this);
    prevCol->addWidget(m_preview, 1);
    m_live = new QCheckBox(tr("Preview changes in the whole IDE"), this);
    prevCol->addWidget(m_live);
    top->addLayout(prevCol, 1);
    v->addLayout(top, 3);

    // ---- role table
    auto *filterRow = new QHBoxLayout;
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("Filter display items (e.g. keyword, tab, status)"));
    m_filter->setClearButtonEnabled(true);
    filterRow->addWidget(m_filter, 1);
    m_reset = new QPushButton(tr("Use Default"), this);
    m_reset->setToolTip(tr("Reset the selected item to the value of the parent theme"));
    filterRow->addWidget(m_reset);
    v->addLayout(filterRow);
    m_roles = new QTreeWidget(this);
    m_roles->setColumnCount(4);
    m_roles->setHeaderLabels({tr("Display item"), tr("Color"), tr("Bold"), tr("Italic")});
    m_roles->setRootIsDecorated(true);
    m_roles->setUniformRowHeights(true);
    m_roles->setAlternatingRowColors(false);
    m_roles->header()->setStretchLastSection(false);
    m_roles->header()->setSectionResizeMode(ColName, QHeaderView::Stretch);
    m_roles->header()->setSectionResizeMode(ColColor, QHeaderView::Interactive);
    m_roles->header()->resizeSection(ColColor, 130);
    m_roles->header()->resizeSection(ColBold, 44);
    m_roles->header()->resizeSection(ColItalic, 48);
    m_roles->setIconSize(QSize(28, 14));
    v->addWidget(m_roles, 4);

    m_rename = nullptr;
    m_delete = nullptr;
    connect(dup, &QToolButton::clicked, this, &ThemeEditorPage::duplicateTheme);
    connect(ren, &QToolButton::clicked, this, &ThemeEditorPage::renameTheme);
    connect(del, &QToolButton::clicked, this, &ThemeEditorPage::deleteTheme);
    connect(imp, &QToolButton::clicked, this, &ThemeEditorPage::importTheme);
    connect(exp, &QToolButton::clicked, this, &ThemeEditorPage::exportTheme);
    connect(m_reset, &QPushButton::clicked, this, &ThemeEditorPage::resetRole);
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur, QListWidgetItem *prev) {
        if (!cur)
            return;
        const QString name = cur->data(Qt::UserRole).toString();
        if (name == m_selected)
            return;
        if (m_dirty && prev) {
            const auto r = QMessageBox::question(this, tr("Themes"),
                                                 tr("Save changes to \"%1\"?").arg(m_selected),
                                                 QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
            if (r == QMessageBox::Cancel) {
                QSignalBlocker b(m_list);
                m_list->setCurrentItem(prev);
                return;
            }
            if (r == QMessageBox::Save) {
                QString err;
                if (!ThemeManager::instance().saveUserTheme(m_edit, &err))
                    QMessageBox::warning(this, tr("Themes"), err);
            }
        }
        selectTheme(name);
    });
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &f) {
        for (int g = 0; g < m_roles->topLevelItemCount(); ++g) {
            QTreeWidgetItem *grp = m_roles->topLevelItem(g);
            int visible = 0;
            for (int i = 0; i < grp->childCount(); ++i) {
                QTreeWidgetItem *it = grp->child(i);
                const bool show = f.isEmpty() || it->text(ColName).contains(f, Qt::CaseInsensitive)
                                  || it->data(ColName, RoleKey).toString().contains(f, Qt::CaseInsensitive)
                                  || grp->text(ColName).contains(f, Qt::CaseInsensitive);
                it->setHidden(!show);
                visible += show;
            }
            grp->setHidden(visible == 0);
        }
    });
    connect(m_roles, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it, int col) {
        if (it->parent() && col != ColBold && col != ColItalic)
            editColor(it);
    });
    connect(m_roles, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int col) {
        if (!it->parent() || (col != ColBold && col != ColItalic))
            return;
        const QString key = it->data(ColName, RoleKey).toString();
        if (!isSyntaxRole(key))
            return;
        ThemeColor tc = m_edit.entry(key);
        const bool on = it->checkState(col) == Qt::Checked;
        if ((col == ColBold ? tc.bold : tc.italic) == on)
            return;
        if (!ensureEditable()) {
            QSignalBlocker b(m_roles);
            it->setCheckState(col, on ? Qt::Unchecked : Qt::Checked);
            return;
        }
        (col == ColBold ? tc.bold : tc.italic) = on;
        m_edit.colors.insert(key, tc);
        setDirty(true);
        refreshPreview();
    });
    connect(m_live, &QCheckBox::toggled, this, [this](bool on) {
        if (on) {
            ThemeManager::instance().preview(m_edit);
            m_previewing = true;
        } else if (m_previewing) {
            ThemeManager::instance().endPreview();
            m_previewing = false;
        }
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeListChanged, this, [this] {
        if (!m_dirty)
            reloadList(m_selected);
    });

    populateRoles();
    reloadList(ThemeManager::instance().current().name);
}

QString ThemeEditorPage::uniqueName(const QString &base) const
{
    QString name = base;
    int n = 2;
    while (ThemeManager::instance().hasTheme(name))
        name = base + QStringLiteral(" ") + QString::number(n++);
    return name;
}

void ThemeEditorPage::reloadList(const QString &select)
{
    QSignalBlocker b(m_list);
    m_list->clear();
    const QString active = ThemeManager::instance().current().name;
    QListWidgetItem *sel = nullptr;
    for (const QString &name : ThemeManager::instance().themeNames()) {
        const Theme raw = ThemeManager::instance().rawTheme(name);
        auto *it = new QListWidgetItem(m_list);
        it->setData(Qt::UserRole, name);
        QString label = name;
        if (raw.builtIn)
            label += tr("  (built-in)");
        it->setText(label);
        if (name == active) {
            QFont f = it->font();
            f.setBold(true);
            it->setFont(f);
        }
        // Small two-tone swatch: window + accent.
        const Theme r = ThemeManager::instance().theme(name);
        QPixmap pm(16, 16);
        pm.fill(r.color(QStringLiteral("window")));
        QPainter p(&pm);
        p.fillRect(8, 0, 8, 16, r.color(QStringLiteral("editor.background")));
        p.fillRect(0, 12, 16, 4, r.color(QStringLiteral("statusBar")));
        p.setPen(QColor(0, 0, 0, 100));
        p.drawRect(0, 0, 15, 15);
        p.end();
        it->setIcon(QIcon(pm));
        if (name == select)
            sel = it;
    }
    if (!sel && m_list->count())
        sel = m_list->item(0);
    m_selected.clear();
    if (sel) {
        m_list->setCurrentItem(sel);
        selectTheme(sel->data(Qt::UserRole).toString());
    }
}

void ThemeEditorPage::selectTheme(const QString &name)
{
    m_selected = name;
    m_edit = ThemeManager::instance().theme(name);
    m_edit.builtIn = ThemeManager::instance().rawTheme(name).builtIn;
    m_edit.filePath = ThemeManager::instance().rawTheme(name).filePath;
    setDirty(false);
    const QString desc = m_edit.description.isEmpty() ? QString() : m_edit.description + QStringLiteral(" ");
    m_info->setText(desc
                    + (m_edit.builtIn ? tr("Built-in themes are read-only; editing one creates a copy.")
                                      : tr("Stored in %1").arg(m_edit.filePath)));
    for (int g = 0; g < m_roles->topLevelItemCount(); ++g)
        for (int i = 0; i < m_roles->topLevelItem(g)->childCount(); ++i)
            updateRoleItem(m_roles->topLevelItem(g)->child(i));
    refreshPreview();
}

void ThemeEditorPage::populateRoles()
{
    QSignalBlocker b(m_roles);
    m_roles->clear();
    QHash<QString, QTreeWidgetItem *> groups;
    for (const Theme::RoleInfo &ri : Theme::roles()) {
        const QString g = QString::fromLatin1(ri.group);
        QTreeWidgetItem *grp = groups.value(g);
        if (!grp) {
            grp = new QTreeWidgetItem(m_roles, {g});
            QFont f = grp->font(ColName);
            f.setBold(true);
            grp->setFont(ColName, f);
            grp->setFlags(Qt::ItemIsEnabled);
            groups.insert(g, grp);
        }
        auto *it = new QTreeWidgetItem(grp, {QString::fromLatin1(ri.label)});
        const QString key = QString::fromLatin1(ri.key);
        it->setData(ColName, RoleKey, key);
        it->setToolTip(ColName, key);
        if (isSyntaxRole(key)) {
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
            it->setCheckState(ColBold, Qt::Unchecked);
            it->setCheckState(ColItalic, Qt::Unchecked);
        }
    }
    m_roles->expandAll();
}

void ThemeEditorPage::updateRoleItem(QTreeWidgetItem *it)
{
    QSignalBlocker b(m_roles);
    const QString key = it->data(ColName, RoleKey).toString();
    const ThemeColor tc = m_edit.entry(key);
    it->setIcon(ColColor, QIcon(swatch(tc.color)));
    it->setText(ColColor, tc.color.isValid() ? tc.color.name(tc.color.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb).toUpper()
                                             : tr("(none)"));
    if (isSyntaxRole(key)) {
        it->setCheckState(ColBold, tc.bold ? Qt::Checked : Qt::Unchecked);
        it->setCheckState(ColItalic, tc.italic ? Qt::Checked : Qt::Unchecked);
    }
}

bool ThemeEditorPage::ensureEditable()
{
    if (!m_edit.builtIn)
        return true;
    const auto r = QMessageBox::question(this, tr("Themes"),
                                         tr("\"%1\" is a built-in theme and cannot be modified.\n\n"
                                            "Create an editable copy?")
                                             .arg(m_edit.name));
    if (r != QMessageBox::Yes)
        return false;
    duplicateTheme();
    return !m_edit.builtIn;
}

void ThemeEditorPage::editColor(QTreeWidgetItem *it)
{
    const QString key = it->data(ColName, RoleKey).toString();
    if (!ensureEditable())
        return;
    // The selection may have changed (duplicate); find the same row again.
    ThemeColor tc = m_edit.entry(key);
    const QColor picked = QColorDialog::getColor(tc.color, this, tr("Color for %1").arg(it->text(ColName)),
                                                 QColorDialog::ShowAlphaChannel);
    if (!picked.isValid() || picked == tc.color)
        return;
    tc.color = picked;
    m_edit.colors.insert(key, tc);
    updateRoleItem(it);
    setDirty(true);
    refreshPreview();
}

void ThemeEditorPage::resetRole()
{
    QTreeWidgetItem *it = m_roles->currentItem();
    if (!it || !it->parent() || m_edit.builtIn)
        return;
    const QString key = it->data(ColName, RoleKey).toString();
    const QString parent = m_edit.inherits.isEmpty() ? (m_edit.dark ? QStringLiteral("Dark") : QStringLiteral("Light"))
                                                     : m_edit.inherits;
    const Theme base = ThemeManager::instance().theme(parent);
    if (!base.colors.contains(key))
        return;
    m_edit.colors.insert(key, base.entry(key));
    updateRoleItem(it);
    setDirty(true);
    refreshPreview();
}

void ThemeEditorPage::setDirty(bool dirty)
{
    m_dirty = dirty;
    if (QListWidgetItem *it = m_list->currentItem()) {
        QString label = it->data(Qt::UserRole).toString();
        if (m_edit.builtIn)
            label += tr("  (built-in)");
        if (dirty)
            label += QStringLiteral(" *");
        it->setText(label);
    }
}

void ThemeEditorPage::refreshPreview()
{
    m_preview->setTheme(m_edit);
    if (m_live->isChecked()) {
        ThemeManager::instance().preview(m_edit);
        m_previewing = true;
    }
}

void ThemeEditorPage::duplicateTheme()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New Theme"), tr("Theme name:"), QLineEdit::Normal,
                                               uniqueName(m_edit.name + tr(" Copy")), &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (ThemeManager::instance().hasTheme(name)) {
        QMessageBox::warning(this, tr("Themes"), tr("A theme named \"%1\" already exists.").arg(name));
        return;
    }
    Theme t = m_edit;
    t.inherits = m_edit.builtIn ? m_edit.name : m_edit.inherits;
    t.name = name;
    t.builtIn = false;
    t.filePath.clear();
    t.description = tr("Based on %1").arg(m_edit.name);
    QString err;
    if (!ThemeManager::instance().saveUserTheme(t, &err)) {
        QMessageBox::warning(this, tr("Themes"), err);
        return;
    }
    m_dirty = false;
    reloadList(name);
}

void ThemeEditorPage::renameTheme()
{
    if (m_edit.builtIn) {
        QMessageBox::information(this, tr("Themes"), tr("Built-in themes cannot be renamed."));
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename Theme"), tr("New name:"), QLineEdit::Normal, m_edit.name, &ok)
                             .trimmed();
    if (!ok || name.isEmpty() || name == m_edit.name)
        return;
    if (ThemeManager::instance().hasTheme(name)) {
        QMessageBox::warning(this, tr("Themes"), tr("A theme named \"%1\" already exists.").arg(name));
        return;
    }
    const QString old = m_edit.name;
    const bool wasActive = Settings::str(QStringLiteral("env/theme")) == old;
    Theme t = m_edit;
    t.name = name;
    t.filePath.clear();
    QString err;
    if (!ThemeManager::instance().saveUserTheme(t, &err) || !ThemeManager::instance().deleteUserTheme(old, &err)) {
        QMessageBox::warning(this, tr("Themes"), err);
        return;
    }
    if (wasActive)
        ThemeManager::instance().setTheme(name);
    m_dirty = false;
    reloadList(name);
}

void ThemeEditorPage::deleteTheme()
{
    if (m_edit.builtIn) {
        QMessageBox::information(this, tr("Themes"), tr("Built-in themes cannot be deleted."));
        return;
    }
    if (QMessageBox::question(this, tr("Themes"), tr("Delete the theme \"%1\"? This cannot be undone.").arg(m_edit.name))
        != QMessageBox::Yes)
        return;
    QString err;
    if (!ThemeManager::instance().deleteUserTheme(m_edit.name, &err)) {
        QMessageBox::warning(this, tr("Themes"), err);
        return;
    }
    m_dirty = false;
    reloadList(Settings::str(QStringLiteral("env/theme")));
}

void ThemeEditorPage::importTheme()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Import Theme"), QDir::homePath(), tr("Theme files (*.json)"));
    if (path.isEmpty())
        return;
    QString name, err;
    if (!ThemeManager::instance().importTheme(path, &name, &err)) {
        QMessageBox::warning(this, tr("Import Theme"), err);
        return;
    }
    m_dirty = false;
    reloadList(name);
}

void ThemeEditorPage::exportTheme()
{
    QString safe = m_edit.name;
    safe.replace(u' ', u'-');
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Theme"), QDir::homePath() + u'/' + safe + QStringLiteral(".json"),
                                                      tr("Theme files (*.json)"));
    if (path.isEmpty())
        return;
    QString err;
    if (m_dirty) {
        // Export the working copy, including unsaved edits.
        QFile f(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            Theme t = m_edit;
            t.inherits.clear();
            f.write(t.toJson());
            return;
        }
        err = f.errorString();
    } else if (ThemeManager::instance().exportTheme(m_edit.name, path, &err)) {
        return;
    }
    QMessageBox::warning(this, tr("Export Theme"), err);
}

bool ThemeEditorPage::apply(QString *error)
{
    if (m_dirty && !m_edit.builtIn) {
        if (!ThemeManager::instance().saveUserTheme(m_edit, error))
            return false;
        m_dirty = false;
    }
    m_previewing = false;
    if (!m_selected.isEmpty())
        ThemeManager::instance().setTheme(m_selected);
    reloadList(m_selected);
    return true;
}

void ThemeEditorPage::revert()
{
    if (m_previewing) {
        ThemeManager::instance().endPreview();
        m_previewing = false;
    }
}
