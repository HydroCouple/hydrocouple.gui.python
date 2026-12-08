/**
 * @file test_debug_variables.cpp
 * @brief DebugVariables: scopes as roots, children fetched once on demand, late replies dropped.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "DebugVariables.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest>

using namespace SwmmvisAutomation;

class TestDebugVariables : public QObject
{
    Q_OBJECT

    /** @brief A fetch that records each reference asked for and answers when told. */
    struct Fetcher {
        QList<int> asked;
        QList<DebugVariables::Done> pending;
        DebugVariables::Fetch fetch()
        {
            return [this](int reference, const DebugVariables::Done &done) {
                asked << reference;
                pending << done;
            };
        }
        void answer(int which, const QJsonArray &variables, bool ok = true)
        {
            pending[which](ok, variables);
        }
    };
    static QJsonObject variable(const char *name, const char *value, const char *type,
                                int reference = 0)
    {
        return {
            {"name", name}, {"value", value}, {"type", type}, {"variablesReference", reference}};
    }
    static QString text(const QAbstractItemModel &model, const QModelIndex &parent, int row,
                        int column)
    {
        return model.data(model.index(row, column, parent)).toString();
    }

private slots:
    void scopesAreRootsWithChildrenFetchedOnce()
    {
        Fetcher fetcher;
        DebugVariables model(fetcher.fetch());
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.columnCount(), 3);
        QCOMPARE(model.headerData(0, Qt::Horizontal).toString(), QString("Name"));
        QCOMPARE(model.headerData(1, Qt::Horizontal).toString(), QString("Value"));
        QCOMPARE(model.headerData(2, Qt::Horizontal).toString(), QString("Type"));

        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        model.setScopes(
            {QJsonObject{{"name", "Locals"}, {"variablesReference", 1001}},
             QJsonObject{{"name", "Globals"}, {"variablesReference", 1002}, {"expensive", true}}});
        QCOMPARE(reset.count(), 1);
        QCOMPARE(model.rowCount(), 2);
        const auto locals = model.index(0, 0);
        QCOMPARE(model.data(locals).toString(), QString("Locals"));
        QCOMPARE(text(model, {}, 1, 0), QString("Globals"));
        QCOMPARE(model.reference(locals), 1001);
        QVERIFY(model.hasChildren(locals));
        QVERIFY(model.canFetchMore(locals));
        QCOMPARE(model.rowCount(locals), 0);

        // Expanding asks the adapter once; while the answer is pending nothing is asked again.
        model.fetchMore(locals);
        QCOMPARE(fetcher.asked, QList<int>{1001});
        QVERIFY(!model.canFetchMore(locals));
        model.fetchMore(locals);
        QCOMPARE(fetcher.asked.size(), 1);
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        fetcher.answer(0, {variable("a", "3", "int"), variable("items", "{'a': 3}", "dict", 7),
                           variable("total", "7", "int")});
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(inserted.first().at(0).toModelIndex(), locals);
        QCOMPARE(model.rowCount(locals), 3);
        QCOMPARE(text(model, locals, 0, 0), QString("a"));
        QCOMPARE(text(model, locals, 0, 1), QString("3"));
        QCOMPARE(text(model, locals, 0, 2), QString("int"));
        QCOMPARE(text(model, locals, 1, 0), QString("items"));
        QCOMPARE(text(model, locals, 2, 1), QString("7"));
        QVERIFY(!model.canFetchMore(locals)); // fetched: never asked for again
        model.fetchMore(locals);
        QCOMPARE(fetcher.asked.size(), 1);

        // A plain value has no children; a container has them, fetched the same way.
        const auto a = model.index(0, 0, locals);
        const auto items = model.index(1, 0, locals);
        QVERIFY(!model.hasChildren(a));
        QVERIFY(!model.canFetchMore(a));
        QVERIFY(model.hasChildren(items));
        QCOMPARE(model.reference(items), 7);
        QCOMPARE(model.parent(items), locals);
        QCOMPARE(model.parent(locals), QModelIndex());
        model.fetchMore(items);
        QCOMPARE(fetcher.asked, (QList<int>{1001, 7}));
        fetcher.answer(1, {variable("'a'", "3", "int"), variable("len()", "1", "int")});
        QCOMPARE(model.rowCount(items), 2);
        QCOMPARE(text(model, items, 0, 0), QString("'a'"));
        QCOMPARE(model.index(0, 1, items).data(Qt::ToolTipRole).toString(), QString("3"));
        QCOMPARE(model.parent(model.index(1, 0, items)), items);

        // A failed fetch leaves an empty, fetched node.
        const auto globals = model.index(1, 0);
        model.fetchMore(globals);
        fetcher.answer(2, {}, false);
        QCOMPARE(model.rowCount(globals), 0);
        QVERIFY(!model.canFetchMore(globals));
    }

    void clearDropsEverythingAndLateReplies()
    {
        Fetcher fetcher;
        DebugVariables model(fetcher.fetch());
        model.setScopes({QJsonObject{{"name", "Locals"}, {"variablesReference", 5}}});
        model.fetchMore(model.index(0, 0));
        QCOMPARE(fetcher.asked.size(), 1);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        model.clear();
        QCOMPARE(reset.count(), 1);
        QCOMPARE(model.rowCount(), 0);
        // The answer to the old session's request arrives after the clear: nothing changes.
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        fetcher.answer(0, {variable("x", "1", "int")});
        QCOMPARE(inserted.count(), 0);
        QCOMPARE(model.rowCount(), 0);
        // New scopes replace old ones the same way, and the old pending answer is still ignored.
        model.setScopes({QJsonObject{{"name", "Locals"}, {"variablesReference", 6}}});
        QCOMPARE(model.rowCount(), 1);
        model.fetchMore(model.index(0, 0));
        QCOMPARE(fetcher.asked, (QList<int>{5, 6}));
        fetcher.answer(1, {variable("y", "2", "int")});
        QCOMPARE(model.rowCount(model.index(0, 0)), 1);
        QCOMPARE(text(model, model.index(0, 0), 0, 0), QString("y"));
    }
};

QTEST_MAIN(TestDebugVariables)
#include "test_debug_variables.moc"
