/**
 * @file test_console_model.cpp
 * @brief ConsoleModel: the REPL channel, channels by run, titles, and lines and prompts sent from
 * a worker thread arriving on the GUI thread in the order they were sent.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "ConsoleModel.hpp"

#include <QSignalSpy>
#include <QThread>
#include <QtTest>

using namespace SwmmvisAutomation;

class TestConsoleModel : public QObject
{
    Q_OBJECT

private slots:
    void startsWithTheRepl()
    {
        ConsoleModel model;
        QCOMPARE(model.channels(), QStringList{ConsoleModel::repl});
        QCOMPARE(model.title(ConsoleModel::repl), QString("REPL"));
        QVERIFY(model.lines(ConsoleModel::repl).isEmpty());
        QCOMPARE(model.prompt(), QString(">>> "));
    }

    void channelsKeepTheirTitleAndLines()
    {
        ConsoleModel model;
        QSignalSpy added(&model, &ConsoleModel::channelAdded);
        model.addChannel("run-1", "Run 1");
        model.append("run-1", "first");
        model.addChannel("run-1", "Another title");
        QCOMPARE(added.count(), 1);
        QCOMPARE(model.title("run-1"), QString("Run 1"));
        QCOMPARE(model.lines("run-1"), QStringList{"first"});

        // A line for an unknown channel adds it, titled by its identity.
        model.append("run-2", "second");
        QCOMPARE(model.channels(), (QStringList{ConsoleModel::repl, "run-1", "run-2"}));
        QCOMPARE(model.title("run-2"), QString("run-2"));
        QCOMPARE(added.count(), 2);
    }

    void titlesChangeOnlyForKnownChannels()
    {
        ConsoleModel model;
        model.addChannel("problems", "Problems");
        QSignalSpy changed(&model, &ConsoleModel::titleChanged);
        model.setTitle("problems", "Problems (2)");
        model.setTitle("problems", "Problems (2)");
        model.setTitle("ghost", "Ghost");
        QCOMPARE(changed.count(), 1);
        QCOMPARE(model.title("problems"), QString("Problems (2)"));
        QVERIFY(!model.channels().contains("ghost"));
    }

    void promptFollowsMore()
    {
        ConsoleModel model;
        QSignalSpy changed(&model, &ConsoleModel::promptChanged);
        model.setMore(true);
        model.setMore(true);
        QCOMPARE(model.prompt(), QString("... "));
        model.setMore(false);
        QCOMPARE(model.prompt(), QString(">>> "));
        QCOMPARE(changed.count(), 2);
    }

    /** @brief A worker's lines and prompt changes reach the model on its thread, in order. */
    void workerCallsArriveOnTheGuiThreadInOrder()
    {
        ConsoleModel model;
        QStringList seen;
        bool offThread = false;
        // Direct: the slot runs in the thread that emits, so an emission off the GUI thread shows.
        connect(
            &model, &ConsoleModel::lineAppended, &model,
            [&](const QString &, const QString &line) {
                offThread |= QThread::currentThread() != model.thread();
                seen << line;
            },
            Qt::DirectConnection);
        QThread *worker = QThread::create([&model]() {
            for (int i = 0; i < 100; ++i)
                model.append("run-1", QString::number(i));
            model.setMore(true);
        });
        worker->start();
        QVERIFY(worker->wait(10000));
        delete worker;
        // Nothing changes until the GUI thread runs its queued calls.
        QVERIFY(seen.isEmpty());
        QCOMPARE(model.channels(), QStringList{ConsoleModel::repl});
        QCOMPARE(model.prompt(), QString(">>> "));
        QTRY_COMPARE(seen.size(), 100);
        QStringList expected;
        for (int i = 0; i < 100; ++i)
            expected << QString::number(i);
        QCOMPARE(seen, expected);
        QCOMPARE(model.lines("run-1"), expected);
        QVERIFY(!offThread);
        QTRY_COMPARE(model.prompt(), QString("... "));
    }
};

QTEST_GUILESS_MAIN(TestConsoleModel)
#include "test_console_model.moc"
