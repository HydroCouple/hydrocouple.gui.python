/**
 * @file test_python_status.cpp
 * @brief The status bar's Python item: the base's version, and the environment Python runs in,
 * or will start in, with a tip that says which and why.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "PythonStatusText.hpp"

#include <QRegularExpression>
#include <QtTest>

using namespace SwmmvisAutomation;

class TestPythonStatus : public QObject
{
    Q_OBJECT

    static QString text(const QString &environment)
    {
        return QString("Python %1 · environment %2").arg(basePythonVersion(), environment);
    }

private slots:
    /** @brief The pinned base's version, on every platform: Windows's site-packages
     * (`Lib/site-packages`) names none. */
    void versionIsThePinnedBaseVersion()
    {
        QVERIFY2(QRegularExpression(R"(^3\.\d+$)").match(basePythonVersion()).hasMatch(),
                 qPrintable(basePythonVersion()));
        QCOMPARE(basePythonVersion(), QStringLiteral(SWMMVIS_BASE_PYTHON_VERSION));
        const auto site = QStringLiteral(SWMMVIS_SITE_RELATIVE);
        if (site.contains("python"))
            QVERIFY(site.contains("python" + basePythonVersion()));
    }

    /** @brief Before Python starts: where it will start, the project's environment first. */
    void notStartedNamesWhereItWillStart()
    {
        auto status = pythonStatusText("not-started", {}, {}, {}, "default", {});
        QCOMPARE(status.text, text("default"));
        QCOMPARE(status.tip, QString("Python has not started yet. It starts in the environment "
                                     "default the first time a script, a tool or the console "
                                     "needs it."));
        status = pythonStatusText("not-started", {}, {}, "alpha", "default", "restart for numpy");
        QCOMPARE(status.text, text("alpha"));
        QVERIFY(status.tip.contains("starts in the environment alpha"));
        // A restart concerns a running Python only.
        QVERIFY(!status.tip.contains("numpy"));
    }

    /** @brief While Python runs: where it runs, whatever the project now names. */
    void runningNamesWhereItRuns()
    {
        auto status = pythonStatusText("running", "beta", {}, "alpha", "default", {});
        QCOMPARE(status.text, text("beta"));
        QCOMPARE(status.tip, QString("Python runs in the environment beta."));
        status = pythonStatusText("running", "beta", {}, {}, "default", "numpy 2.1 was installed.");
        QCOMPARE(status.tip,
                 QString("Python runs in the environment beta.\nnumpy 2.1 was installed."));
    }

    void disabledSaysWhy()
    {
        const auto status =
            pythonStatusText("disabled", {}, "the base runtime is missing", {}, "default", {});
        QCOMPARE(status.text, text("default"));
        QCOMPARE(status.tip, QString("Python cannot start: the base runtime is missing"));
    }
};

QTEST_GUILESS_MAIN(TestPythonStatus)
#include "test_python_status.moc"
