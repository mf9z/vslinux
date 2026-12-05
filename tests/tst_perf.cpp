// Performance benchmarks for the hot paths. Each case measures wall-clock time
// for a realistic workload, prints it, and fails only on a gross regression
// (thresholds are ~10x below what a modest laptop achieves), so the suite is
// safe to run in CI. scripts/benchmark.sh collects the numbers for
// docs/PERFORMANCE.md.
#include "build/DiagnosticParser.h"
#include "core/ThemeManager.h"
#include "debug/GdbMiParser.h"
#include "editor/CodeEditor.h"
#include "editor/CppHighlighter.h"
#include "editor/CppLexer.h"
#include "ui/MainWindow.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace {

// ~60 lines of varied, realistic C++ repeated to the requested size.
QString makeSource(int lines)
{
    static const char *chunk[] = {
        "// Shapes.cpp : geometry helpers used by the demo.",
        "#include <algorithm>",
        "#include <memory>",
        "#include \"Shapes.h\"",
        "",
        "namespace demo {",
        "",
        "/// Returns the area of a circle with radius `r`.",
        "double Circle::area() const",
        "{",
        "    constexpr double pi = 3.14159265358979323846;",
        "    return pi * m_radius * m_radius; // pi r^2",
        "}",
        "",
        "std::string Circle::name() const { return \"Circle\"; }",
        "",
        "template <typename T, typename... Args>",
        "std::unique_ptr<T> make(Args &&...args)",
        "{",
        "    static_assert(std::is_base_of_v<Shape, T>, \"T must derive from Shape\");",
        "    return std::make_unique<T>(std::forward<Args>(args)...);",
        "}",
        "",
        "/* Builds the default scene:",
        "   one circle, one rectangle and a triangle. */",
        "std::vector<std::unique_ptr<Shape>> makeScene()",
        "{",
        "    std::vector<std::unique_ptr<Shape>> scene;",
        "    scene.reserve(4);",
        "    scene.push_back(make<Circle>(1.5));",
        "    scene.push_back(make<Rectangle>(2.0, 3.25));",
        "    scene.push_back(make<Triangle>(3.0, 4.0, 5.0));",
        "    for (std::size_t i = 0; i < scene.size(); ++i) {",
        "        if (scene[i]->area() <= 0.0)",
        "            throw std::runtime_error(\"degenerate shape at index \" + std::to_string(i));",
        "        else if (i % 2 == 0 && scene[i]->name() != \"Circle\")",
        "            continue;",
        "    }",
        "    const auto raw = R\"(C:\\\\path\\\\with \"quotes\")\";",
        "    char c = '\\n';",
        "    unsigned long long mask = 0xFFFF'FFFFull >> 3;",
        "    std::sort(scene.begin(), scene.end(), [](const auto &a, const auto &b) {",
        "        return a->area() < b->area();",
        "    });",
        "#if defined(VSL_DEBUG)",
        "    std::cerr << \"scene: \" << scene.size() << \" shapes\\n\";",
        "#endif",
        "    return scene;",
        "}",
        "",
        "class Hexagon final : public Shape",
        "{",
        "public:",
        "    explicit Hexagon(double side) noexcept : m_side(side) {}",
        "    [[nodiscard]] double area() const override { return 2.598076211 * m_side * m_side; }",
        "    std::string name() const override { return \"Hexagon\"; }",
        "",
        "private:",
        "    double m_side = 0.0;",
        "};",
        "",
        "} // namespace demo",
    };
    constexpr int n = int(sizeof(chunk) / sizeof(*chunk));
    QString s;
    s.reserve(lines * 40);
    for (int i = 0; i < lines; ++i) {
        s += QLatin1String(chunk[i % n]);
        s += u'\n';
    }
    return s;
}

QJsonObject g_results;

void report(const char *name, double value, const char *unit)
{
    qInfo().noquote() << QStringLiteral("PERF %1: %2 %3").arg(QLatin1String(name)).arg(value, 0, 'f', 2).arg(QLatin1String(unit));
    g_results.insert(QLatin1String(name), QJsonObject{{QStringLiteral("value"), value}, {QStringLiteral("unit"), QLatin1String(unit)}});
}

template <typename F>
double bestMs(int runs, F &&f)
{
    double best = 1e18;
    for (int i = 0; i < runs; ++i) {
        QElapsedTimer t;
        t.start();
        f();
        best = qMin(best, t.nsecsElapsed() / 1e6);
    }
    return best;
}

} // namespace

class TestPerf : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        Q_INIT_RESOURCE(resources);
        ThemeManager::instance().loadThemes();
        ThemeManager::instance().setTheme(QStringLiteral("Dark"));
    }

    void cleanupTestCase()
    {
        const QByteArray out = qgetenv("VSL_PERF_OUT");
        if (out.isEmpty())
            return;
        QFile f(QString::fromLocal8Bit(out));
        if (f.open(QIODevice::WriteOnly))
            f.write(QJsonDocument(g_results).toJson());
    }

    void lexerThroughput()
    {
        const QString src = makeSource(200000);
        const QList<QStringView> lines = QStringView(src).split(u'\n');
        qsizetype spans = 0;
        const double ms = bestMs(5, [&] {
            int state = CppLexer::Normal;
            QString raw;
            spans = 0;
            for (QStringView l : lines) {
                const CppLexer::LineResult r = CppLexer::lexLine(l, state, &raw);
                state = r.endState;
                spans += r.spans.size();
            }
        });
        const double mb = src.size() * 2 / 1e6; // UTF-16 bytes
        report("lexer_mb_per_s", mb / (ms / 1000), "MB/s");
        report("lexer_lines_per_s", lines.size() / (ms / 1000) / 1e6, "M lines/s");
        QVERIFY(spans > lines.size());
        QVERIFY2(lines.size() / (ms / 1000) > 300000, "lexer slower than 300k lines/s");
    }

    void highlightLargeFile()
    {
        // 20k lines is a large hand-written source file (sqlite3.c is ~250k).
        const QString src = makeSource(20000);
        const double ms = bestMs(3, [&] {
            QTextDocument doc;
            CppHighlighter hl(&doc);
            doc.setPlainText(src); // QSyntaxHighlighter highlights synchronously
        });
        report("highlight_20k_lines_ms", ms, "ms");
        QVERIFY2(ms < 5000, "highlighting 20k lines took > 5 s");
    }

    void openLargeFileInEditor()
    {
        const QString src = makeSource(20000);
        CodeEditor ed;
        ed.resize(1200, 800);
        ed.show();
        QVERIFY(QTest::qWaitForWindowExposed(&ed));
        QElapsedTimer t;
        t.start();
        ed.setPlainText(src);
        (void)ed.grab(); // first full paint, margins included
        const double ms = t.nsecsElapsed() / 1e6;
        report("editor_open_20k_lines_ms", ms, "ms");
        QVERIFY2(ms < 8000, "opening a 20k-line file took > 8 s");
    }

    void keystrokeLatency()
    {
        // Typing in the middle of a big file: edit + incremental re-highlight + repaint.
        const QString src = makeSource(20000);
        CodeEditor ed;
        ed.resize(1200, 800);
        ed.setPlainText(src);
        ed.show();
        QVERIFY(QTest::qWaitForWindowExposed(&ed));
        QTextCursor c(ed.document()->findBlockByNumber(10000));
        c.movePosition(QTextCursor::EndOfBlock);
        ed.setTextCursor(c);
        ed.centerCursor();
        (void)ed.grab();
        constexpr int keys = 200;
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < keys; ++i) {
            QTest::keyClick(&ed, Qt::Key_X);
            (void)ed.grab();
        }
        const double perKey = t.nsecsElapsed() / 1e6 / keys;
        report("keystroke_latency_ms", perKey, "ms");
        QVERIFY2(perKey < 50, "keystroke + repaint slower than 50 ms");
    }

    void diagnosticParser()
    {
        QStringList lines;
        for (int i = 0; i < 100000; ++i) {
            switch (i % 4) {
            case 0: lines << QStringLiteral("src/main.cpp:%1:9: warning: unused variable 'x%1' [-Wunused-variable]").arg(i); break;
            case 1: lines << QStringLiteral("src/Shapes.cpp:%1:5: error: 'foo' was not declared in this scope").arg(i); break;
            case 2: lines << QStringLiteral("   %1 |     int x = 42;").arg(i); break;
            default: lines << QStringLiteral("/usr/bin/ld: main.o: in function `main': undefined reference to `bar()'"); break;
            }
        }
        int found = 0;
        const double ms = bestMs(3, [&] {
            found = 0;
            for (const QString &l : std::as_const(lines))
                found += DiagnosticParser::parseLine(l, QStringLiteral("/tmp/proj")).has_value();
        });
        report("diagnostics_lines_per_s", lines.size() / (ms / 1000) / 1e6, "M lines/s");
        QVERIFY(found >= 75000);
    }

    void gdbMiParser()
    {
        const QString rec = QStringLiteral(
            "^done,stack=[frame={level=\"0\",addr=\"0x0000555555555189\",func=\"main\",file=\"main.cpp\","
            "fullname=\"/home/u/Demo/main.cpp\",line=\"15\",arch=\"i386:x86-64\"},frame={level=\"1\","
            "addr=\"0x00007ffff7829d90\",func=\"__libc_start_call_main\",from=\"/usr/lib/libc.so.6\"}],"
            "variables=[{name=\"a\",type=\"const double\",value=\"7.0685834705770345\"},"
            "{name=\"total\",type=\"double\",value=\"0\"}]");
        constexpr int n = 100000;
        int ok = 0;
        const double ms = bestMs(3, [&] {
            ok = 0;
            for (int i = 0; i < n; ++i)
                ok += GdbMiParser::parse(rec).kind == MiRecord::Kind::Result;
        });
        report("gdbmi_records_per_s", n / (ms / 1000) / 1e3, "k records/s");
        QCOMPARE(ok, n);
    }

    void mainWindowFirstPaint()
    {
        // Construct the full IDE window (menus, toolbars, 12 tool windows),
        // show it and render the first frame.
        QElapsedTimer t;
        t.start();
        auto *w = new MainWindow;
        w->resize(1600, 900);
        w->show();
        (void)w->grab();
        const double ms = t.nsecsElapsed() / 1e6;
        report("main_window_first_paint_ms", ms, "ms");
        m_window = w;
        QVERIFY2(ms < 3000, "main window took > 3 s to construct and paint");
    }

    void themeSwitch()
    {
        // Restyle the whole live IDE window and repaint it.
        QVERIFY(m_window);
        ThemeManager &tm = ThemeManager::instance();
        const QStringList names = tm.themeNames();
        const double ms = bestMs(3, [&] {
            for (const QString &n : names) {
                tm.setTheme(n);
                QCoreApplication::processEvents();
                (void)m_window->grab();
            }
        });
        tm.setTheme(QStringLiteral("Dark"));
        report("theme_switch_ms", ms / names.size(), "ms");
        delete m_window;
        QVERIFY2(ms / names.size() < 1000, "theme switch slower than 1 s");
    }

private:
    QWidget *m_window = nullptr;
};

QTEST_MAIN(TestPerf)
#include "tst_perf.moc"
