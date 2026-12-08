/**
 * @file test_breakpoints.cpp
 * @brief BreakpointModel: breakpoints by file, toggled and kept in the plugin settings under clean
 * paths; a session's verification is transient. CodeEdit: a click in the margin toggles that line,
 * and the widget shows breakpoints and the paused line.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "BreakpointModel.hpp"
#include "CodeEdit.hpp"
#include "fakes/FakeSettings.hpp"

#include <QFileInfo>
#include <QPlainTextDocumentLayout>
#include <QSignalSpy>
#include <QTextDocument>
#include <QtTest>

using namespace SwmmvisAutomation;
using Testing::FakeSettings;

/** @brief A file under a folder that is absolute on every platform: on Windows "/w" takes the
 * current drive, as the breakpoint model's cleaning does. */
static QString w(const char *file)
{
    return QFileInfo(QStringLiteral("/w/") + QLatin1String(file)).absoluteFilePath();
}

class TestBreakpoints : public QObject
{
    Q_OBJECT

private slots:
    void toggleSetsAndClearsLines()
    {
        FakeSettings settings;
        BreakpointModel model(&settings);
        QSignalSpy changed(&model, &BreakpointModel::changed);
        QVERIFY(model.toggle(w("a.py"), 8));
        QVERIFY(model.toggle(w("a.py"), 3));
        QCOMPARE(model.lines(w("a.py")), (QList<int>{3, 8}));
        QVERIFY(!model.toggle(w("a.py"), 8));
        QCOMPARE(model.lines(w("a.py")), QList<int>{3});
        QCOMPARE(model.paths(), QStringList{w("a.py")});
        QCOMPARE(changed.count(), 3);
        QCOMPARE(changed.last().first().toString(), QString(w("a.py")));
        // A file without breakpoints is forgotten.
        QVERIFY(!model.toggle(w("a.py"), 3));
        QVERIFY(model.paths().isEmpty());
        QVERIFY(model.lines(w("none.py")).isEmpty());
    }

    void persistsInThePluginSettingsUnderCleanPaths()
    {
        FakeSettings settings;
        {
            BreakpointModel model(&settings);
            model.toggle(w("sub/../a.py"), 5);
            model.toggle(w("b.py"), 2);
            model.toggle(w("b.py"), 12);
        }
        QVERIFY(settings.values.contains("breakpoints"));
        BreakpointModel again(&settings);
        QCOMPARE(again.lines(w("a.py")), QList<int>{5});
        QCOMPARE(again.lines(w("b.py")), (QList<int>{2, 12}));
        QCOMPARE(again.paths().size(), 2);
        // Clearing the last breakpoint removes the setting.
        again.toggle(w("a.py"), 5);
        again.toggle(w("b.py"), 2);
        again.toggle(w("b.py"), 12);
        QVERIFY(!settings.values.contains("breakpoints"));
    }

    void verificationIsTransient()
    {
        FakeSettings settings;
        BreakpointModel model(&settings);
        model.toggle(w("a.py"), 4);
        model.toggle(w("a.py"), 9);
        QVERIFY(model.isVerified(w("a.py"), 4));
        QSignalSpy lines(&model, &BreakpointModel::changed);
        QSignalSpy verification(&model, &BreakpointModel::verificationChanged);
        model.setUnverified(w("a.py"), {9});
        QVERIFY(model.isVerified(w("a.py"), 4));
        QVERIFY(!model.isVerified(w("a.py"), 9));
        QCOMPARE(model.unverifiedLines(w("a.py")), QList<int>{9});
        QCOMPARE(verification.count(), 1);
        QCOMPARE(lines.count(), 0);
        model.setUnverified(w("a.py"), {9}); // the same list says nothing new
        QCOMPARE(verification.count(), 1);
        // Toggling a line forgets its verdict; a session's end forgets them all.
        model.toggle(w("a.py"), 9);
        model.toggle(w("a.py"), 9);
        QVERIFY(model.isVerified(w("a.py"), 9));
        model.setUnverified(w("a.py"), {4});
        model.clearUnverified();
        QVERIFY(model.isVerified(w("a.py"), 4));
        QCOMPARE(verification.count(), 3);
        BreakpointModel again(&settings);
        QVERIFY(again.isVerified(w("a.py"), 4));
    }

    void marginClickTogglesTheLine()
    {
        CodeEdit edit;
        QTextDocument document;
        document.setDocumentLayout(new QPlainTextDocumentLayout(&document));
        document.setPlainText("a = 1\nb = 2\nc = 3\nd = 4\ne = 5\nf = 6\n");
        edit.showDocument(&document, w("a.py"));
        edit.resize(400, 300);
        edit.show();
        QVERIFY(QTest::qWaitForWindowExposed(&edit));
        QCoreApplication::processEvents();
        int y = -1;
        for (int at = 0; at < edit.height() && y < 0; ++at)
            if (edit.lineAt(at) == 3)
                y = at;
        QVERIFY(y >= 0);
        QSignalSpy toggled(&edit, &CodeEdit::breakpointToggled);
        QTest::mouseClick(edit.margin(), Qt::LeftButton, {}, QPoint(6, y));
        QCOMPARE(toggled.count(), 1);
        QCOMPARE(toggled.first().first().toInt(), 3);
        // Below the last line nothing toggles.
        QTest::mouseClick(edit.margin(), Qt::LeftButton, {}, QPoint(6, edit.height() - 2));
        QCOMPARE(toggled.count(), 1);

        edit.setBreakpoints({3, 5}, {5});
        QCOMPARE(edit.property("breakpoints").toList(), (QVariantList{3, 5}));
        QCOMPARE(edit.property("unverifiedBreakpoints").toList(), QVariantList{5});
        edit.setPausedLine(4);
        QCOMPARE(edit.property("pausedLine").toInt(), 4);
        edit.setPausedLine(0);
        QCOMPARE(edit.property("pausedLine").toInt(), 0);
    }
};

QTEST_MAIN(TestBreakpoints)
#include "test_breakpoints.moc"
