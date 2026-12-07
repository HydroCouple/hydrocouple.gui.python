/**
 * @file test_tool_catalog.cpp
 * @brief ToolCatalog: a trusted workspace's tools become toolbox entries and commands under
 * `py.<workspace>.<tool>`; reading them again updates a tool in place or registers it again;
 * errors reach Output once; coupling and participant tools come from the workspace's
 * configuration and survive a reading of its tools; distrust removes them all.
 * @details The scanner given to the catalog answers as `swmmvis._toolscan` does, from answers the
 * test sets per file, so no Python runs. The workspaces are in this test's evidence folder,
 * rebuilt each run; the user workspace resolves under Qt's test-mode location and is not created.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EnvironmentModel.hpp"
#include "ToolCatalog.hpp"
#include "WorkspaceModel.hpp"
#include "fakes/FakeHost.hpp"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

#include <memory>

using namespace SwmmvisAutomation;
using Testing::FakeHost;

namespace
{
/** @brief A tool as `swmmvis._toolscan` describes one. */
QJsonObject tool(const QString &id, const QString &title, const QStringList &tags = {"analysis"},
                 const QStringList &toolset = {})
{
    return {{"id", id},
            {"title", title},
            {"description", title + " in brief"},
            {"toolset", QJsonArray::fromStringList(toolset)},
            {"tags", QJsonArray::fromStringList(tags)},
            {"line", 3},
            {"function", id},
            {"isolated", false},
            {"validate", QJsonValue::Null},
            {"parameters", QJsonArray()}};
}
} // namespace

class TestToolCatalog : public QObject
{
    Q_OBJECT

    QDir mRoot{QStringLiteral(SWMMVIS_TEST_VERIFICATION_DIRECTORY)};
    /** @brief The scanner's answer for each file: `{"tools": [...], "errors": [...]}`. */
    QHash<QString, QJsonObject> mAnswers;
    QList<QStringList> mScans; ///< The files of each scan, in order.

    static void write(const QString &path, const QByteArray &text = {})
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text);
    }
    /** @brief The workspace `Lab` with @p files in its tools folder, emptied first. */
    QString lab(const QString &name, const QStringList &files, const QByteArray &json = {})
    {
        QDir dir(mRoot.filePath(name));
        dir.removeRecursively();
        mRoot.mkpath(name);
        const auto folder = QFileInfo(dir.path()).canonicalFilePath();
        write(folder + "/swmmvis-workspace.json",
              json.isEmpty() ? QByteArray(R"({"name": "Lab"})") : json);
        for (const auto &file : files)
            write(folder + "/tools/" + file);
        return folder;
    }
    void answer(const QString &file, const QJsonArray &tools, const QJsonArray &errors = {})
    {
        mAnswers[file] = QJsonObject{{"tools", tools}, {"errors", errors}};
    }

    /** @brief The models and the catalog for one test, the catalog reading with the scanner. */
    struct Fixture {
        FakeHost host;
        std::unique_ptr<EnvironmentModel> environments;
        std::unique_ptr<WorkspaceModel> workspaces;
        std::unique_ptr<ToolCatalog> catalog;
    };
    void start(Fixture &fixture, const QStringList &added, bool trusted = true)
    {
        fixture.host.pluginSettings.values["workspaces"] = added;
        if (trusted)
            fixture.host.pluginSettings.values["trustedWorkspaces"] = added;
        fixture.environments = std::make_unique<EnvironmentModel>(&fixture.host.pluginSettings,
                                                                  mRoot.filePath("base"));
        fixture.workspaces =
            std::make_unique<WorkspaceModel>(&fixture.host, fixture.environments.get());
        fixture.catalog = std::make_unique<ToolCatalog>(
            &fixture.host, fixture.workspaces.get(), fixture.environments.get(),
            [] { return QString(); }, nullptr,
            [this](const QStringList &files) {
                mScans << files;
                QJsonObject found;
                for (const auto &file : files)
                    found[file] = mAnswers.value(file);
                return QJsonObject{{"files", found}};
            });
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        mRoot.removeRecursively();
        QVERIFY(mRoot.mkpath("."));
        write(mRoot.filePath("base/bin/python3"));
    }
    void init()
    {
        mAnswers.clear();
        mScans.clear();
    }

    void registersAWorkspacesTools()
    {
        const auto folder = lab("registers", {"flows.py", "depths.py"});
        answer(folder + "/tools/flows.py", {tool("peak-flow", "Peak flow", {"flow"}, {"Flows"})});
        answer(folder + "/tools/depths.py", {tool("max-depth", "Maximum depth")});
        Fixture fixture;
        start(fixture, {folder});
        auto &toolbox = fixture.host.toolbox;

        QCOMPARE(mScans.size(), 1);
        QCOMPARE(mScans[0], (QStringList{folder + "/tools/depths.py", folder + "/tools/flows.py"}));
        QCOMPARE(toolbox.tools.keys(), (QStringList{"py.lab.max-depth", "py.lab.peak-flow"}));
        const auto spec = toolbox.tools["py.lab.peak-flow"];
        QCOMPARE(spec.actionId, QString("py.lab.peak-flow"));
        QCOMPARE(spec.tags, QStringList{"flow"});
        QCOMPARE(spec.toolboxTitle, QString("Python tools"));
        QCOMPARE(spec.toolsets.size(), 2);
        QCOMPARE(spec.toolsets[0].id, QString("lab"));
        QCOMPARE(spec.toolsets[0].title, QString("Lab"));
        QCOMPARE(spec.toolsets[1].id, QString("flows"));
        QCOMPARE(fixture.host.uiHost.actions["py.lab.peak-flow"]->text(), QString("Peak flow"));

        const auto listed = fixture.catalog->tool("py.lab.peak-flow");
        QCOMPARE(listed["localId"].toString(), QString("peak-flow"));
        QCOMPARE(listed["source"].toString(), QString("lab"));
        QCOMPARE(listed["workspace"].toString(), folder);
        QCOMPARE(listed["file"].toString(), folder + "/tools/flows.py");
        QVERIFY(fixture.host.output.lines.isEmpty());
    }

    void readsAWorkspaceOnlyWhenTrusted()
    {
        const auto folder = lab("trust", {"flows.py"});
        answer(folder + "/tools/flows.py", {tool("peak-flow", "Peak flow")});
        Fixture fixture;
        start(fixture, {folder}, false);
        QVERIFY(mScans.isEmpty());
        QVERIFY(fixture.host.toolbox.tools.isEmpty());

        fixture.workspaces->trust(folder);
        QCOMPARE(mScans.size(), 1);
        QVERIFY(fixture.host.toolbox.tools.contains("py.lab.peak-flow"));

        // Distrust unregisters the tool and its command.
        fixture.workspaces->distrust(folder);
        QVERIFY(fixture.host.toolbox.tools.isEmpty());
        QVERIFY(!fixture.host.uiHost.actions.contains("py.lab.peak-flow"));
        QVERIFY(fixture.catalog->tools().isEmpty());
    }

    void readingAgainUpdatesInPlaceOrRegistersAgain()
    {
        const auto folder = lab("again", {"flows.py"});
        const auto file = folder + "/tools/flows.py";
        answer(file, {tool("peak-flow", "Peak flow"), tool("low-flow", "Low flow")});
        Fixture fixture;
        start(fixture, {folder});
        auto &toolbox = fixture.host.toolbox;
        QCOMPARE(toolbox.registrations, 2);
        QSignalSpy changedInPlace(fixture.catalog.get(), &ToolCatalog::toolChanged);

        // A new title: the same registration, the command renamed.
        answer(file, {tool("peak-flow", "Highest flow"), tool("low-flow", "Low flow")});
        fixture.catalog->rescan();
        QCOMPARE(toolbox.registrations, 2);
        QStringList changedIds;
        for (const auto &arguments : changedInPlace)
            changedIds << arguments[0].toString();
        QVERIFY2(changedIds == QStringList{"py.lab.peak-flow"}, qPrintable(changedIds.join(", ")));
        // A scanned tool has no kind; reading the catalog never adds one.
        QVERIFY(!fixture.catalog->tool("py.lab.low-flow").contains("kind"));
        QCOMPARE(fixture.host.uiHost.actions["py.lab.peak-flow"]->text(), QString("Highest flow"));

        // New tags: the toolbox keeps tags from registration, so the tool is registered again.
        answer(file,
               {tool("peak-flow", "Highest flow", {"flow", "peak"}), tool("low-flow", "Low flow")});
        fixture.catalog->rescan();
        QCOMPARE(toolbox.registrations, 3);
        QCOMPARE(toolbox.tools["py.lab.peak-flow"].tags, (QStringList{"flow", "peak"}));

        // A tool no longer in its file is unregistered.
        answer(file, {tool("peak-flow", "Highest flow", {"flow", "peak"})});
        fixture.catalog->rescan();
        QVERIFY(!toolbox.tools.contains("py.lab.low-flow"));
        QVERIFY(!fixture.host.uiHost.actions.contains("py.lab.low-flow"));
        QCOMPARE(fixture.catalog->tools().size(), 1);
    }

    void errorsReachOutputOnceAtTheirLine()
    {
        const auto folder = lab("errors", {"a.py", "b.py"});
        const QJsonObject broken{
            {"line", 7}, {"function", "broken"}, {"message", "tags must be a list"}};
        answer(folder + "/tools/a.py", {tool("shared", "Shared")}, {broken});
        answer(folder + "/tools/b.py", {tool("shared", "Shared again")});
        Fixture fixture;
        start(fixture, {folder});
        const auto &lines = fixture.host.output.lines;

        QCOMPARE(lines.size(), 2);
        QCOMPARE(lines[0].path, folder + "/tools/a.py");
        QCOMPARE(lines[0].line, 7);
        QVERIFY2(lines[0].text.contains("tool broken is not registered: tags must be a list"),
                 qPrintable(lines[0].text));
        // The second file's tool repeats an id: the first file's is kept.
        QCOMPARE(lines[1].path, folder + "/tools/b.py");
        QVERIFY2(lines[1].text.contains("id shared is already used in a.py"),
                 qPrintable(lines[1].text));
        QCOMPARE(fixture.catalog->tool("py.lab.shared")["title"].toString(), QString("Shared"));
        QCOMPARE(fixture.catalog->errors().size(), 2);

        // Reading again reports nothing new.
        fixture.catalog->rescan();
        QCOMPARE(lines.size(), 2);
    }

    /** @brief The participant regression of 505a7be: reading a folder's tools again kept its
     * coupling tools but dropped its participants. */
    void configurationToolsSurviveReadingTheFolderAgain()
    {
        const auto folder = lab("configuration", {"flows.py"}, R"({
            "name": "Lab",
            "runs": [
                {"kind": "coupling", "name": "Tide", "driver": "tide.py",
                 "models": {"sewer": "sewer.inp"}, "interval": 60},
                {"kind": "participant", "name": "Gate", "driver": "gate.py", "interval": 30}
            ]})");
        answer(folder + "/tools/flows.py", {tool("peak-flow", "Peak flow")});
        Fixture fixture;
        start(fixture, {folder});
        auto &toolbox = fixture.host.toolbox;
        const QStringList all{"py.coupling.lab.tide", "py.lab.peak-flow",
                              "py.participant.lab.gate"};
        QCOMPARE(toolbox.tools.keys(), all);
        QCOMPARE(toolbox.tools["py.coupling.lab.tide"].toolsets[0].id, QString("coupling"));
        QCOMPARE(toolbox.tools["py.participant.lab.gate"].toolsets[0].id, QString("participants"));
        QCOMPARE(fixture.catalog->tool("py.participant.lab.gate")["kind"].toString(),
                 QString("participant"));

        fixture.catalog->rescan();
        QCOMPARE(toolbox.tools.keys(), all);
        QCOMPARE(toolbox.registrations, 3);
    }

    void aHostWithoutAToolboxIsToldOnce()
    {
        const auto folder = lab("no_toolbox", {"flows.py"});
        answer(folder + "/tools/flows.py", {tool("peak-flow", "Peak flow"), tool("low", "Low")});
        QObject plain; // outlives the fixture
        Fixture fixture;
        fixture.host.lifetimeObject = &plain;
        start(fixture, {folder});
        QVERIFY(fixture.host.uiHost.actions.isEmpty());
        QCOMPARE(fixture.host.output.lines.size(), 1);
        QVERIFY(fixture.host.output.lines[0].text.contains("no Analysis Toolbox"));
        fixture.catalog->rescan();
        QCOMPARE(fixture.host.output.lines.size(), 1);
    }
};

QTEST_MAIN(TestToolCatalog)
#include "test_tool_catalog.moc"
