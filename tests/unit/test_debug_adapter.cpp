/**
 * @file test_debug_adapter.cpp
 * @brief DebugAdapter: Debug Adapter Protocol framing over a device, replies matched by request
 * sequence in any order, events, errors and the device's end. DebugSession over a fake adapter:
 * initialize and attach with a listening port, breakpoints of every file at `initialized`, then
 * configurationDone; `stopped` locates the paused line; steps and continue; a breakpoint change
 * during the session; `terminated`; end disconnects without terminating the debuggee.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "BreakpointModel.hpp"
#include "ConsoleModel.hpp"
#include "DebugAdapter.hpp"
#include "DebugSession.hpp"
#include "DebugVariables.hpp"
#include "fakes/FakeHost.hpp"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QtTest>

using namespace SwmmvisAutomation;
using Testing::FakeHost;

/** @brief A file under a folder that is absolute on every platform: on Windows "/w" takes the
 * current drive, as the breakpoint model's cleaning does. */
static QString w(const char *file)
{
    return QFileInfo(QStringLiteral("/w/") + QLatin1String(file)).absoluteFilePath();
}

/** @brief The adapter's end of the wire: records requests, answers and sends events on demand. */
class FakeDebugpy : public QObject
{
    Q_OBJECT
public:
    FakeDebugpy()
    {
        const auto name = QStringLiteral("swmmvis-test-dap-%1-%2")
                              .arg(QCoreApplication::applicationPid())
                              .arg(++count);
        QLocalServer::removeServer(name);
        server.listen(name);
        connect(&server, &QLocalServer::newConnection, this, [this]() {
            socket = server.nextPendingConnection();
            connect(socket, &QLocalSocket::readyRead, this, &FakeDebugpy::read);
        });
    }
    QString name() const { return server.serverName(); }
    /** @brief The request with command, or an empty object. */
    QJsonObject request(const QString &command) const
    {
        for (const auto &message : requests)
            if (message["command"].toString() == command)
                return message;
        return {};
    }
    /** @brief The most recent request with command, or an empty object. */
    QJsonObject last(const QString &command) const
    {
        for (auto it = requests.crbegin(); it != requests.crend(); ++it)
            if ((*it)["command"].toString() == command)
                return *it;
        return {};
    }
    int countOf(const QString &command) const
    {
        int result = 0;
        for (const auto &message : requests)
            result += message["command"].toString() == command;
        return result;
    }
    void respond(const QJsonObject &request, const QJsonObject &body = {}, bool success = true,
                 const QString &message = {})
    {
        QJsonObject response{{"seq", ++seq},
                             {"type", "response"},
                             {"request_seq", request["seq"]},
                             {"success", success},
                             {"command", request["command"]}};
        if (!body.isEmpty())
            response["body"] = body;
        if (!message.isEmpty())
            response["message"] = message;
        write(DebugAdapter::frame(response));
    }
    void event(const QString &name, const QJsonObject &body = {})
    {
        write(DebugAdapter::frame(
            {{"seq", ++seq}, {"type", "event"}, {"event", name}, {"body", body}}));
    }
    void write(const QByteArray &bytes)
    {
        socket->write(bytes);
        socket->flush();
    }

    QLocalServer server;
    QLocalSocket *socket = nullptr;
    QList<QJsonObject> requests;
    int seq = 0;
    static inline int count = 0;

private:
    void read()
    {
        buffer += socket->readAll();
        for (;;) {
            const auto end = buffer.indexOf("\r\n\r\n");
            if (end < 0)
                return;
            qsizetype length = -1;
            for (const auto &header : buffer.left(end).split('\n'))
                if (header.trimmed().toLower().startsWith("content-length:"))
                    length = header.mid(header.indexOf(':') + 1).trimmed().toLongLong();
            if (length < 0 || buffer.size() < end + 4 + length)
                return;
            requests.append(QJsonDocument::fromJson(buffer.mid(end + 4, length)).object());
            buffer.remove(0, end + 4 + length);
        }
    }
    QByteArray buffer;
};

class TestDebugAdapter : public QObject
{
    Q_OBJECT

    /** @brief A session says when the adapter listens for the debuggee (debugpy's own
     * `debugpyWaitingForServer` event), which is when a job may connect to it; it says so no
     * longer once the session has ended. */
    void sessionReportsWhenTheAdapterListens()
    {
        FakeHost host;
        ConsoleModel console;
        BreakpointModel breakpoints(host.settings());
        DebugSession session(&host, &console, &breakpoints, "python-not-run");
        FakeDebugpy fake;
        auto *socket = connectTo(fake, &session);
        QVERIFY(socket);
        session.startOn(socket, 5555);
        QVERIFY(!session.listening());
        QTRY_COMPARE(fake.countOf("initialize"), 1);
        fake.respond(fake.request("initialize"), {{"supportsConfigurationDoneRequest", true}});
        QTRY_COMPARE(fake.countOf("attach"), 1);
        QVERIFY(!session.listening());
        QSignalSpy changed(&session, &DebugSession::changed);
        fake.event("debugpyWaitingForServer", {{"host", "127.0.0.1"}, {"port", 5555}});
        QTRY_VERIFY(session.listening());
        QVERIFY(changed.count() >= 1);
        QCOMPARE(session.state(), QString("starting"));
        fake.event("initialized");
        QTRY_COMPARE(fake.countOf("configurationDone"), 1);
        fake.respond(fake.request("configurationDone"));
        fake.respond(fake.request("attach"));
        QTRY_COMPARE(session.state(), QString("running"));
        QVERIFY(session.listening());
        session.end();
        QTRY_COMPARE(fake.countOf("disconnect"), 1);
        fake.respond(fake.request("disconnect"));
        QTRY_COMPARE(session.state(), QString("idle"));
        QVERIFY(!session.listening());
    }
    /** @brief A client socket connected to fake, or null. */
    static QLocalSocket *connectTo(FakeDebugpy &fake, QObject *parent)
    {
        auto *socket = new QLocalSocket(parent);
        socket->connectToServer(fake.name());
        if (!socket->waitForConnected(5000))
            return nullptr;
        for (int i = 0; i < 500 && !fake.socket; ++i)
            QTest::qWait(10);
        return fake.socket ? socket : nullptr;
    }

private slots:
    void repliesMatchRequestsInAnyOrder()
    {
        FakeDebugpy fake;
        QObject owner;
        auto *socket = connectTo(fake, &owner);
        QVERIFY(socket);
        DebugAdapter adapter(socket);
        QStringList order;
        QJsonObject firstBody, secondBody;
        adapter.request("initialize", {{"clientID", "test"}},
                        [&](bool ok, const QJsonObject &body, const QString &) {
                            QVERIFY(ok);
                            firstBody = body;
                            order << "initialize";
                        });
        adapter.request("threads", {}, [&](bool ok, const QJsonObject &body, const QString &) {
            QVERIFY(ok);
            secondBody = body;
            order << "threads";
        });
        QTRY_COMPARE(fake.requests.size(), 2);
        QCOMPARE(fake.requests[0]["seq"].toInt(), 1);
        QCOMPARE(fake.requests[0]["type"].toString(), QString("request"));
        QCOMPARE(fake.requests[0]["arguments"].toObject()["clientID"].toString(), QString("test"));
        QCOMPARE(fake.requests[1]["seq"].toInt(), 2);
        QCOMPARE(fake.requests[1]["command"].toString(), QString("threads"));
        fake.respond(fake.requests[1], {{"threads", QJsonArray{QJsonObject{{"id", 1}}}}});
        fake.respond(fake.requests[0], {{"supportsConfigurationDoneRequest", true}});
        QTRY_COMPARE(order.size(), 2);
        QCOMPARE(order, (QStringList{"threads", "initialize"}));
        QCOMPARE(secondBody["threads"].toArray().size(), 1);
        QVERIFY(firstBody["supportsConfigurationDoneRequest"].toBool());
    }

    void framingSurvivesSplitsAndJoins()
    {
        FakeDebugpy fake;
        QObject owner;
        auto *socket = connectTo(fake, &owner);
        QVERIFY(socket);
        DebugAdapter adapter(socket);
        QSignalSpy events(&adapter, &DebugAdapter::event);
        int replies = 0;
        adapter.request("a", {}, [&](bool ok, const QJsonObject &, const QString &) {
            QVERIFY(ok);
            ++replies;
        });
        adapter.request("b", {}, [&](bool ok, const QJsonObject &, const QString &) {
            QVERIFY(ok);
            ++replies;
        });
        QTRY_COMPARE(fake.requests.size(), 2);
        // One response split after its header, then a response and an event in one write.
        const auto first = DebugAdapter::frame({{"seq", 1},
                                                {"type", "response"},
                                                {"request_seq", 1},
                                                {"success", true},
                                                {"command", "a"}});
        const auto split = first.indexOf("\r\n\r\n") + 4;
        fake.write(first.left(split));
        QTest::qWait(50);
        QCOMPARE(replies, 0);
        fake.write(first.mid(split));
        QTRY_COMPARE(replies, 1);
        const auto second = DebugAdapter::frame({{"seq", 2},
                                                 {"type", "response"},
                                                 {"request_seq", 2},
                                                 {"success", true},
                                                 {"command", "b"}});
        const auto stopped = DebugAdapter::frame({{"seq", 3},
                                                  {"type", "event"},
                                                  {"event", "stopped"},
                                                  {"body", QJsonObject{{"threadId", 7}}}});
        fake.write(second + stopped);
        QTRY_COMPARE(replies, 2);
        QTRY_COMPARE(events.count(), 1);
        QCOMPARE(events.first().at(0).toString(), QString("stopped"));
        QCOMPARE(events.first().at(1).toJsonObject()["threadId"].toInt(), 7);
    }

    void errorsAndTheDevicesEndReachTheReplies()
    {
        FakeDebugpy fake;
        QObject owner;
        auto *socket = connectTo(fake, &owner);
        QVERIFY(socket);
        DebugAdapter adapter(socket);
        QSignalSpy closed(&adapter, &DebugAdapter::closed);
        QString failure, ending;
        adapter.request("evaluate", {{"expression", "x"}},
                        [&](bool ok, const QJsonObject &, const QString &message) {
                            QVERIFY(!ok);
                            failure = message;
                        });
        adapter.request("continue", {}, [&](bool ok, const QJsonObject &, const QString &message) {
            QVERIFY(!ok);
            ending = message;
        });
        QTRY_COMPARE(fake.requests.size(), 2);
        fake.respond(fake.requests[0], {}, false, "name 'x' is not defined");
        QTRY_COMPARE(failure, QString("name 'x' is not defined"));
        fake.socket->disconnectFromServer();
        QTRY_COMPARE(closed.count(), 1);
        QVERIFY(!ending.isEmpty());
        // A request after the end fails at once.
        bool answered = false;
        adapter.request("threads", {}, [&](bool ok, const QJsonObject &, const QString &) {
            QVERIFY(!ok);
            answered = true;
        });
        QVERIFY(answered);
    }

    void sessionSetsBreakpointsAndTracksPauses()
    {
        FakeHost host;
        ConsoleModel console;
        BreakpointModel breakpoints(host.settings());
        breakpoints.toggle(w("a.py"), 8);
        breakpoints.toggle(w("b.py"), 3);
        DebugSession session(&host, &console, &breakpoints, "python-not-run");
        QSignalSpy changed(&session, &DebugSession::changed);
        QCOMPARE(session.state(), QString("idle"));

        FakeDebugpy fake;
        auto *socket = connectTo(fake, &session);
        QVERIFY(socket);
        session.startOn(socket, 4321);
        QCOMPARE(session.state(), QString("starting"));
        QCOMPARE(session.port(), 4321);
        QTRY_COMPARE(fake.countOf("initialize"), 1);
        const auto initialize = fake.request("initialize")["arguments"].toObject();
        QCOMPARE(initialize["adapterID"].toString(), QString("debugpy"));
        QVERIFY(initialize["linesStartAt1"].toBool());
        QCOMPARE(initialize["pathFormat"].toString(), QString("path"));
        fake.respond(fake.request("initialize"), {{"supportsConfigurationDoneRequest", true}});
        QTRY_COMPARE(fake.countOf("attach"), 1);
        const auto attach = fake.request("attach")["arguments"].toObject();
        QCOMPARE(attach["listen"].toObject()["host"].toString(), QString("127.0.0.1"));
        QCOMPARE(attach["listen"].toObject()["port"].toInt(), 4321);
        QVERIFY(attach["justMyCode"].toBool());

        // The debuggee connected: every file's breakpoints, then configurationDone.
        fake.event("initialized");
        QTRY_COMPARE(fake.countOf("setBreakpoints"), 2);
        QTRY_COMPARE(fake.countOf("configurationDone"), 1);
        QJsonObject forA, forB;
        for (const auto &message : fake.requests)
            if (message["command"] == "setBreakpoints") {
                const auto arguments = message["arguments"].toObject();
                if (arguments["source"].toObject()["path"] == w("a.py"))
                    forA = message;
                else
                    forB = message;
            }
        QCOMPARE(forA["arguments"]
                     .toObject()["breakpoints"]
                     .toArray()
                     .first()
                     .toObject()["line"]
                     .toInt(),
                 8);
        QCOMPARE(forB["arguments"].toObject()["source"].toObject()["path"].toString(),
                 QString(w("b.py")));
        fake.respond(forA,
                     {{"breakpoints", QJsonArray{QJsonObject{{"verified", false}, {"line", 8}}}}});
        fake.respond(forB,
                     {{"breakpoints", QJsonArray{QJsonObject{{"verified", true}, {"line", 3}}}}});
        QTRY_VERIFY(!breakpoints.isVerified(w("a.py"), 8));
        QVERIFY(breakpoints.isVerified(w("b.py"), 3));
        fake.respond(fake.request("configurationDone"));
        fake.respond(fake.request("attach"));
        QTRY_COMPARE(session.state(), QString("running"));

        // Paused at a breakpoint: the top frame locates it.
        fake.event("stopped",
                   {{"reason", "breakpoint"}, {"threadId", 7}, {"allThreadsStopped", true}});
        QTRY_COMPARE(fake.countOf("stackTrace"), 1);
        QCOMPARE(fake.request("stackTrace")["arguments"].toObject()["threadId"].toInt(), 7);
        fake.respond(
            fake.request("stackTrace"),
            {{"stackFrames", QJsonArray{QJsonObject{{"id", 1},
                                                    {"name", "compute"},
                                                    {"line", 8},
                                                    {"column", 1},
                                                    {"source", QJsonObject{{"path", w("a.py")}}}}}},
             {"totalFrames", 1}});
        QTRY_COMPARE(session.state(), QString("paused"));
        QCOMPARE(session.pausedPath(), QString(w("a.py")));
        QCOMPARE(session.pausedLine(), 8);
        QCOMPARE(session.threadId(), 7);

        // Step over: running until the next stop.
        session.stepOver();
        QCOMPARE(session.state(), QString("running"));
        QCOMPARE(session.pausedLine(), 0);
        QTRY_COMPARE(fake.countOf("next"), 1);
        QCOMPARE(fake.request("next")["arguments"].toObject()["threadId"].toInt(), 7);
        fake.respond(fake.request("next"));
        fake.event("continued", {{"threadId", 7}}); // said for the session's own steps too
        fake.event("stopped", {{"reason", "step"}, {"threadId", 7}});
        QTRY_COMPARE(fake.countOf("stackTrace"), 2);
        fake.respond(fake.last("stackTrace"),
                     {{"stackFrames",
                       QJsonArray{QJsonObject{{"id", 2},
                                              {"name", "compute"},
                                              {"line", 9},
                                              {"source", QJsonObject{{"path", w("a.py")}}}}}}});
        QTRY_COMPARE(session.pausedLine(), 9);
        QCOMPARE(session.state(), QString("paused"));

        // A resume the session did not ask for ends the pause it shows.
        fake.event("continued", {{"threadId", 7}});
        QTRY_COMPARE(session.state(), QString("running"));
        QCOMPARE(session.pausedLine(), 0);
        fake.event("stopped", {{"reason", "step"}, {"threadId", 7}});
        QTRY_COMPARE(fake.countOf("stackTrace"), 3);
        fake.respond(fake.last("stackTrace"),
                     {{"stackFrames",
                       QJsonArray{QJsonObject{{"id", 2},
                                              {"name", "compute"},
                                              {"line", 9},
                                              {"source", QJsonObject{{"path", w("a.py")}}}}}}});
        QTRY_COMPARE(session.pausedLine(), 9);

        // A breakpoint changed during the session is sent again, for its file only.
        breakpoints.toggle(w("a.py"), 12);
        QTRY_COMPARE(fake.countOf("setBreakpoints"), 3);
        const auto resent = fake.last("setBreakpoints")["arguments"].toObject();
        QCOMPARE(resent["source"].toObject()["path"].toString(), QString(w("a.py")));
        QCOMPARE(resent["breakpoints"].toArray().size(), 2);
        fake.respond(fake.last("setBreakpoints"),
                     {{"breakpoints", QJsonArray{QJsonObject{{"verified", true}, {"line", 8}},
                                                 QJsonObject{{"verified", true}, {"line", 12}}}}});
        QTRY_VERIFY(breakpoints.isVerified(w("a.py"), 8));
        // Step into and out, then continue.
        session.stepInto();
        QTRY_COMPARE(fake.countOf("stepIn"), 1);
        fake.respond(fake.request("stepIn"));
        fake.event("stopped", {{"reason", "step"}, {"threadId", 7}});
        QTRY_COMPARE(fake.countOf("stackTrace"), 4);
        fake.respond(
            fake.last("stackTrace"),
            {{"stackFrames",
              QJsonArray{QJsonObject{
                  {"id", 3}, {"line", 20}, {"source", QJsonObject{{"path", w("b.py")}}}}}}});
        QTRY_COMPARE(session.pausedPath(), QString(w("b.py")));
        session.stepOut();
        QTRY_COMPARE(fake.countOf("stepOut"), 1);
        fake.respond(fake.request("stepOut"));
        fake.event("stopped", {{"reason", "step"}, {"threadId", 7}});
        QTRY_COMPARE(fake.countOf("stackTrace"), 5);
        fake.respond(
            fake.last("stackTrace"),
            {{"stackFrames",
              QJsonArray{QJsonObject{
                  {"id", 4}, {"line", 15}, {"source", QJsonObject{{"path", w("a.py")}}}}}}});
        QTRY_COMPARE(session.pausedLine(), 15);
        session.continueRun();
        QTRY_COMPARE(fake.countOf("continue"), 1);
        fake.respond(fake.request("continue"));
        QCOMPARE(session.state(), QString("running"));

        // The debuggee ended; the owner of the run ends the session, which disconnects without
        // terminating the debuggee and forgets the session's verdicts.
        fake.event("terminated");
        QTRY_COMPARE(session.state(), QString("ending"));
        session.end();
        QTRY_COMPARE(fake.countOf("disconnect"), 1);
        QVERIFY(!fake.request("disconnect")["arguments"].toObject()["terminateDebuggee"].toBool());
        fake.respond(fake.request("disconnect"));
        QTRY_COMPARE(session.state(), QString("idle"));
        QCOMPARE(session.pausedPath(), QString());
        QVERIFY(breakpoints.isVerified(w("a.py"), 8));
        QVERIFY(changed.count() >= 8);
        QVERIFY(host.output.lines.isEmpty()); // nothing went wrong, so Output heard nothing
    }

    void sessionExposesFramesVariablesAndEvaluation()
    {
        FakeHost host;
        ConsoleModel console;
        BreakpointModel breakpoints(host.settings());
        DebugSession session(&host, &console, &breakpoints, "python-not-run");
        auto *variables = session.variables();
        QVERIFY(variables);
        QCOMPARE(variables->rowCount(), 0);
        QSignalSpy frameSelected(&session, &DebugSession::frameSelected);
        QSignalSpy evaluated(&session, &DebugSession::evaluated);

        FakeDebugpy fake;
        auto *socket = connectTo(fake, &session);
        QVERIFY(socket);
        session.startOn(socket, 4322);
        QTRY_COMPARE(fake.countOf("initialize"), 1);
        fake.respond(fake.request("initialize"));
        QTRY_COMPARE(fake.countOf("attach"), 1);
        fake.event("initialized");
        QTRY_COMPARE(fake.countOf("configurationDone"), 1);
        fake.respond(fake.request("configurationDone"));
        fake.respond(fake.request("attach"));
        QTRY_COMPARE(session.state(), QString("running"));
        // Nothing is paused: an evaluation is refused at once, without the adapter.
        session.evaluate("1 + 1");
        QCOMPARE(evaluated.count(), 1);
        QVERIFY(!evaluated.last().at(1).toBool());
        QCOMPARE(fake.countOf("evaluate"), 0);

        // Paused: the whole stack, the thread's name, and the top frame's scopes.
        fake.event("stopped", {{"reason", "breakpoint"}, {"threadId", 3}});
        QTRY_COMPARE(fake.countOf("stackTrace"), 1);
        const auto trace = fake.request("stackTrace")["arguments"].toObject();
        QCOMPARE(trace["threadId"].toInt(), 3);
        QVERIFY(!trace.contains("levels") || trace["levels"].toInt() == 0);
        const auto source = QJsonObject{{"path", w("a.py")}};
        fake.respond(
            fake.request("stackTrace"),
            {{"stackFrames",
              QJsonArray{
                  QJsonObject{{"id", 11}, {"name", "compute"}, {"line", 9}, {"source", source}},
                  QJsonObject{{"id", 12}, {"name", "main"}, {"line", 15}, {"source", source}},
                  QJsonObject{{"id", 13}, {"name", "<module>"}, {"line", 22}, {"source", source}}}},
             {"totalFrames", 3}});
        QTRY_COMPARE(session.state(), QString("paused"));
        QCOMPARE(session.pausedLine(), 9);
        QCOMPARE(session.frameId(), 11);
        const auto frames = session.frames();
        QCOMPARE(frames.size(), 3);
        QCOMPARE(frames[0].toMap()["name"].toString(), QString("compute"));
        QCOMPARE(frames[1].toMap()["line"].toInt(), 15);
        QCOMPARE(frames[2].toMap()["path"].toString(), QString(w("a.py")));
        QCOMPARE(frames[2].toMap()["id"].toInt(), 13);
        QTRY_COMPARE(fake.countOf("threads"), 1);
        fake.respond(fake.request("threads"),
                     {{"threads", QJsonArray{QJsonObject{{"id", 3}, {"name", "MainThread"}},
                                             QJsonObject{{"id", 4}, {"name", "other"}}}}});
        QTRY_COMPARE(session.threadName(), QString("MainThread"));
        QTRY_COMPARE(fake.countOf("scopes"), 1);
        QCOMPARE(fake.request("scopes")["arguments"].toObject()["frameId"].toInt(), 11);
        fake.respond(
            fake.request("scopes"),
            {{"scopes", QJsonArray{QJsonObject{{"name", "Locals"}, {"variablesReference", 21}},
                                   QJsonObject{{"name", "Globals"},
                                               {"variablesReference", 22},
                                               {"expensive", true}}}}});
        QTRY_COMPARE(variables->rowCount(), 2);
        QCOMPARE(variables->index(0, 0).data().toString(), QString("Locals"));
        // Children come from the adapter when a node is expanded.
        variables->fetchMore(variables->index(0, 0));
        QTRY_COMPARE(fake.countOf("variables"), 1);
        QCOMPARE(fake.request("variables")["arguments"].toObject()["variablesReference"].toInt(),
                 21);
        fake.respond(fake.request("variables"),
                     {{"variables", QJsonArray{QJsonObject{{"name", "a"},
                                                           {"value", "3"},
                                                           {"type", "int"},
                                                           {"variablesReference", 0}},
                                               QJsonObject{{"name", "total"},
                                                           {"value", "7"},
                                                           {"type", "int"},
                                                           {"variablesReference", 0}}}}});
        QTRY_COMPARE(variables->rowCount(variables->index(0, 0)), 2);
        QCOMPARE(variables->index(1, 1, variables->index(0, 0)).data().toString(), QString("7"));

        // Evaluation happens in the selected frame, in the REPL's context.
        session.evaluate("total + 1");
        QTRY_COMPARE(fake.countOf("evaluate"), 1);
        const auto evaluate = fake.request("evaluate")["arguments"].toObject();
        QCOMPARE(evaluate["expression"].toString(), QString("total + 1"));
        QCOMPARE(evaluate["frameId"].toInt(), 11);
        QCOMPARE(evaluate["context"].toString(), QString("repl"));
        fake.respond(fake.request("evaluate"),
                     {{"result", "8"}, {"type", "int"}, {"variablesReference", 0}});
        QTRY_COMPARE(evaluated.count(), 2);
        QCOMPARE(evaluated.last().at(0).toString(), QString("total + 1"));
        QVERIFY(evaluated.last().at(1).toBool());
        QCOMPARE(evaluated.last().at(2).toString(), QString("8"));
        QCOMPARE(evaluated.last().at(3).toString(), QString("int"));
        session.evaluate("nosuch");
        QTRY_COMPARE(fake.countOf("evaluate"), 2);
        fake.respond(fake.last("evaluate"), {}, false, "NameError: name 'nosuch' is not defined");
        QTRY_COMPARE(evaluated.count(), 3);
        QVERIFY(!evaluated.last().at(1).toBool());
        QVERIFY(evaluated.last().at(2).toString().contains("NameError"));

        // Another frame: its location is announced (the paused line stays) and its scopes
        // replace the variables. An unknown frame changes nothing.
        session.selectFrame(12);
        QCOMPARE(session.frameId(), 12);
        QCOMPARE(frameSelected.count(), 1);
        QCOMPARE(frameSelected.last().at(0).toString(), QString(w("a.py")));
        QCOMPARE(frameSelected.last().at(1).toInt(), 15);
        QCOMPARE(session.pausedLine(), 9);
        QTRY_COMPARE(fake.countOf("scopes"), 2);
        QCOMPARE(fake.last("scopes")["arguments"].toObject()["frameId"].toInt(), 12);
        fake.respond(
            fake.last("scopes"),
            {{"scopes", QJsonArray{QJsonObject{{"name", "Locals"}, {"variablesReference", 31}}}}});
        QTRY_COMPARE(variables->rowCount(), 1);
        QCOMPARE(variables->reference(variables->index(0, 0)), 31);
        session.selectFrame(99);
        QCOMPARE(session.frameId(), 12);
        QCOMPARE(frameSelected.count(), 1);

        // Resuming forgets the stack and the variables.
        session.stepOver();
        QCOMPARE(session.frames().size(), 0);
        QCOMPARE(session.frameId(), 0);
        QCOMPARE(session.threadName(), QString());
        QCOMPARE(variables->rowCount(), 0);
        QTRY_COMPARE(fake.countOf("next"), 1);
        fake.respond(fake.request("next"));
        fake.event("terminated");
        session.end();
        QTRY_COMPARE(fake.countOf("disconnect"), 1);
        fake.respond(fake.request("disconnect"));
        QTRY_COMPARE(session.state(), QString("idle"));
        QCOMPARE(variables->rowCount(), 0);
    }

    void aSessionDestroyedMidRunLeavesNothingDangling()
    {
        // The session's children go in creation order (the socket, or the adapter process,
        // before the adapter): the adapter must not touch its device afterwards.
        FakeHost host;
        ConsoleModel console;
        BreakpointModel breakpoints(host.settings());
        auto *session = new DebugSession(&host, &console, &breakpoints, "python-not-run");
        FakeDebugpy fake;
        auto *socket = connectTo(fake, session);
        QVERIFY(socket);
        session->startOn(socket, 4323);
        QTRY_COMPARE(fake.countOf("initialize"), 1);
        fake.respond(fake.request("initialize"));
        QTRY_COMPARE(fake.countOf("attach"), 1);
        fake.event("initialized");
        QTRY_COMPARE(fake.countOf("configurationDone"), 1);
        fake.event("stopped", {{"reason", "breakpoint"}, {"threadId", 1}});
        QTRY_COMPARE(fake.countOf("stackTrace"), 1); // left unanswered: a pending reply
        delete session;
        QTRY_VERIFY(fake.socket->state() == QLocalSocket::UnconnectedState);
    }

    void anAdapterThatDiesEndsTheSession()
    {
        FakeHost host;
        ConsoleModel console;
        BreakpointModel breakpoints(host.settings());
        DebugSession session(&host, &console, &breakpoints, "python-not-run");
        FakeDebugpy fake;
        auto *socket = connectTo(fake, &session);
        QVERIFY(socket);
        session.startOn(socket, 4322);
        QTRY_COMPARE(fake.countOf("initialize"), 1);
        fake.respond(fake.request("initialize"));
        QTRY_COMPARE(fake.countOf("attach"), 1);
        fake.event("initialized");
        QTRY_COMPARE(fake.countOf("configurationDone"), 1); // no files: straight to configured
        fake.respond(fake.request("configurationDone"));
        fake.respond(fake.request("attach"));
        QTRY_COMPARE(session.state(), QString("running"));
        fake.socket->disconnectFromServer();
        QTRY_COMPARE(session.state(), QString("idle"));
        QVERIFY(!console.lines("debugger").isEmpty());
    }
};

QTEST_MAIN(TestDebugAdapter)
#include "test_debug_adapter.moc"
