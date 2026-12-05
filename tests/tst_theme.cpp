#include "core/Theme.h"
#include "core/ThemeManager.h"

#include <QRegularExpression>
#include <QTest>

class TestTheme : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        Q_INIT_RESOURCE(resources);
        ThemeManager::instance().loadThemes();
    }
    void builtInsPresent()
    {
        const QStringList names = ThemeManager::instance().themeNames();
        for (const char *n : {"Dark", "Light", "Blue", "Midnight Purple", "High Contrast"})
            QVERIFY2(names.contains(QString::fromLatin1(n)), n);
        QCOMPARE(names.first(), QStringLiteral("Dark"));
    }
    void everyRoleResolves_data()
    {
        QTest::addColumn<QString>("theme");
        for (const QString &n : ThemeManager::instance().themeNames())
            QTest::newRow(n.toUtf8().constData()) << n;
    }
    void everyRoleResolves()
    {
        QFETCH(QString, theme);
        const Theme t = ThemeManager::instance().theme(theme);
        for (const Theme::RoleInfo &r : Theme::roles())
            QVERIFY2(t.color(QString::fromLatin1(r.key)).isValid(), qPrintable(theme + u':' + QString::fromLatin1(r.key)));
    }
    void stylesheetFullySubstituted()
    {
        for (const QString &n : ThemeManager::instance().themeNames()) {
            const QString qss = ThemeManager::buildStyleSheet(ThemeManager::instance().theme(n));
            static const QRegularExpression leftover(QStringLiteral("@[A-Za-z.:-]+@"));
            const auto m = leftover.match(qss);
            QVERIFY2(!m.hasMatch(), qPrintable(n + QStringLiteral(": ") + m.captured()));
        }
    }
    void jsonRoundTrip()
    {
        Theme t = ThemeManager::instance().theme(QStringLiteral("Dark"));
        t.name = QStringLiteral("Copy");
        t.colors.insert(QStringLiteral("syntax.keyword"), {QColor(0x12, 0x34, 0x56), true, true});
        Theme back;
        QString err;
        QVERIFY2(back.loadFromJson(t.toJson(), &err), qPrintable(err));
        QCOMPARE(back.name, QStringLiteral("Copy"));
        QCOMPARE(back.entry(QStringLiteral("syntax.keyword")), t.entry(QStringLiteral("syntax.keyword")));
        QCOMPARE(back.color(QStringLiteral("window")), t.color(QStringLiteral("window")));
    }
    void inheritance()
    {
        Theme child;
        child.name = QStringLiteral("Child");
        child.colors.insert(QStringLiteral("accent"), {QColor(Qt::red)});
        child.resolveAgainst(ThemeManager::instance().theme(QStringLiteral("Light")));
        QCOMPARE(child.color(QStringLiteral("accent")), QColor(Qt::red));
        QCOMPARE(child.color(QStringLiteral("window")),
                 ThemeManager::instance().theme(QStringLiteral("Light")).color(QStringLiteral("window")));
    }
    void userThemeLifecycle()
    {
        ThemeManager &tm = ThemeManager::instance();
        Theme t = tm.theme(QStringLiteral("Dark"));
        t.name = QStringLiteral("Test Theme");
        t.builtIn = false;
        t.filePath.clear();
        QString err;
        QVERIFY2(tm.saveUserTheme(t, &err), qPrintable(err));
        QVERIFY(tm.hasTheme(QStringLiteral("Test Theme")));
        QVERIFY(!tm.saveUserTheme(tm.rawTheme(QStringLiteral("Dark")), &err)); // built-ins are read-only
        QVERIFY(tm.setTheme(QStringLiteral("Test Theme")));
        QVERIFY2(tm.deleteUserTheme(QStringLiteral("Test Theme"), &err), qPrintable(err));
        QVERIFY(!tm.hasTheme(QStringLiteral("Test Theme")));
        QVERIFY(!tm.deleteUserTheme(QStringLiteral("Dark"), &err));
    }
};

QTEST_MAIN(TestTheme)
#include "tst_theme.moc"
