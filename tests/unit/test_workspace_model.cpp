/**
 * @file test_workspace_model.cpp
 * @brief WorkspaceModel: the workspaces of open projects, the user and added folders; their
 * environment bindings, kept by the project or the plugin settings; trust, kept by the user only;
 * run configurations; and file operations that stay inside a workspace.
 * @details The project, the added folder and their files are in this test's evidence folder,
 * rebuilt each run. The user workspace resolves under Qt's test-mode location and is not created.
 * Nothing runs and nothing is moved to the trash.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EnvironmentModel.hpp"
#include "WorkspaceModel.hpp"
#include "fakes/FakeHost.hpp"
#include "fakes/FakeProject.hpp"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

using namespace SwmmvisAutomation;
using Testing::FakeHost;
using Testing::FakeProject;
using Testing::FakeSettings;

class TestWorkspaceModel : public QObject
{
    Q_OBJECT

    QDir mRoot{QStringLiteral(SWMMVIS_TEST_VERIFICATION_DIRECTORY)};

    static void write(const QString &path, const QByteArray &text = {})
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text);
    }
    /** @brief A folder for one test, emptied first. */
    QString folder(const QString &name)
    {
        QDir dir(mRoot.filePath(name));
        dir.removeRecursively();
        mRoot.mkpath(name);
        return QFileInfo(dir.path()).canonicalFilePath();
    }
    /** @brief Environments made from this test's base: `alpha` is registered. */
    void registerAlpha(FakeSettings &settings)
    {
        const auto alpha = mRoot.filePath("envs/alpha");
        write(alpha + "/pyvenv.cfg", "home = " + mRoot.filePath("base/bin").toUtf8() + "\n");
        write(EnvironmentModel::pythonIn(alpha));
        settings.values["environments"] = QVariantMap{{"alpha", alpha}};
    }
    QString base() const { return mRoot.filePath("base"); }
    /** @brief The user workspace as the model lists it. */
    static QString user() { return QDir::cleanPath(WorkspaceModel::userFolder()); }

private slots:
    void initTestCase()
    {
        // userFolder() must not name the user's own application data.
        QStandardPaths::setTestModeEnabled(true);
        mRoot.removeRecursively();
        QVERIFY(mRoot.mkpath("."));
        write(base() + "/bin/python3");
    }

    void listsProjectsThenTheUserThenAddedFolders()
    {
        const auto project = folder("listing/project");
        const auto added = folder("listing/added");
        FakeHost host;
        FakeProject open(project + "/river.oswp");
        host.openProjects << &open;
        host.pluginSettings.values["workspaces"] = QStringList{added};
        EnvironmentModel environments(&host.pluginSettings, base());
        WorkspaceModel model(&host, &environments);

        QCOMPARE(model.folders(), (QStringList{project + "/scripts", user(), added}));
        QCOMPARE(model.kind(project + "/scripts"), QString("project"));
        QCOMPARE(model.name(project + "/scripts"), QString("river scripts"));
        QCOMPARE(model.projectOf(project + "/scripts"), open.identity);
        QCOMPARE(model.kind(user()), QString("user"));
        QCOMPARE(model.kind(added), QString("added"));
        QCOMPARE(model.name(added), QString("added"));
        QVERIFY(model.kind(project).isEmpty());

        // The project names its own folder; a workspace's json names it.
        open.data["folder"] = "automation";
        write(added + "/swmmvis-workspace.json", R"({"name": "Shared tools"})");
        model.refresh();
        QCOMPARE(model.folders().first(), project + "/automation");
        QCOMPARE(model.name(added), QString("Shared tools"));
    }

    void followsProjectsOpeningAndClosing()
    {
        const auto project = folder("following/project");
        FakeHost host;
        EnvironmentModel environments(&host.pluginSettings, base());
        WorkspaceModel model(&host, &environments);
        QCOMPARE(model.folders(), QStringList{user()});

        FakeProject open(project + "/lake.oswp");
        host.openProjects << &open;
        QSignalSpy changed(&model, &WorkspaceModel::changed);
        host.notify("instanceOpened", {{"id", "lake"}});
        // Read after the host's own work for the event.
        QCOMPARE(model.rowCount(), 1);
        QTRY_COMPARE(model.rowCount(), 2);
        QCOMPARE(model.kind(project + "/scripts"), QString("project"));

        host.openProjects.clear();
        host.notify("instanceClosed", {{"id", "lake"}});
        QTRY_COMPARE(model.rowCount(), 1);
        QVERIFY(changed.count() >= 2);
    }

    void bindingsAreKeptByTheProjectOrTheSettings()
    {
        const auto project = folder("bindings/project");
        const auto added = folder("bindings/added");
        FakeHost host;
        registerAlpha(host.pluginSettings);
        FakeProject open(project + "/river.oswp");
        host.openProjects << &open;
        host.pluginSettings.values["workspaces"] = QStringList{added};
        EnvironmentModel environments(&host.pluginSettings, base());
        WorkspaceModel model(&host, &environments);
        const auto scripts = project + "/scripts";

        // Without a binding, the default; never the base.
        QCOMPARE(model.effectiveEnvironment(scripts), QString("default"));
        QVERIFY(!model.setEnvironment(scripts, "base"));
        QVERIFY(!model.setEnvironment(added, "ghost"));
        QVERIFY(!model.setEnvironment(project + "/elsewhere", "alpha"));

        // A project's binding is the project's: the .oswp saves it.
        QVERIFY(model.setEnvironment(scripts, "alpha"));
        QCOMPARE(open.data["environment"].toString(), QString("alpha"));
        QCOMPARE(open.data["folder"].toString(), QString("scripts"));
        QCOMPARE(model.projectEnvironment(), QString("alpha"));
        QVERIFY(!host.pluginSettings.values.contains("workspaceEnvironments"));

        // An added folder's is the user's.
        QVERIFY(model.setEnvironment(added, "alpha"));
        QCOMPARE(host.pluginSettings.values["workspaceEnvironments"].toMap().value(added),
                 QVariant("alpha"));
        // default may be bound before it is made.
        QVERIFY(model.setEnvironment(added, "default"));
        QCOMPARE(model.environment(added), QString("default"));

        // Unbound, the json's environment, then the default.
        QVERIFY(model.setEnvironment(added, {}));
        write(added + "/swmmvis-workspace.json", R"({"environment": "alpha"})");
        model.refresh();
        QCOMPARE(model.environment(added), QString());
        QCOMPARE(model.effectiveEnvironment(added), QString("alpha"));
        QVERIFY(model.setEnvironment(scripts, {}));
        QVERIFY(!open.data.contains("environment"));
        QCOMPARE(model.projectEnvironment(), QString());
    }

    void trustIsTheUsersOnly()
    {
        const auto project = folder("trust/project");
        const auto added = folder("trust/added");
        FakeHost host;
        FakeProject open(project + "/river.oswp");
        host.openProjects << &open;
        host.pluginSettings.values["workspaces"] = QStringList{added};
        EnvironmentModel environments(&host.pluginSettings, base());
        WorkspaceModel model(&host, &environments);
        const auto scripts = project + "/scripts";

        // Only the user workspace starts trusted: a project arrives untrusted.
        QVERIFY(model.isTrusted(user()));
        QVERIFY(!model.isTrusted(scripts));
        QVERIFY(!model.isTrusted(added));

        model.trust(added);
        QVERIFY(model.isTrusted(added));
        QCOMPARE(host.pluginSettings.values["trustedWorkspaces"].toStringList(),
                 QStringList{added});
        // The user workspace stays trusted; a folder that is not listed is not trusted.
        model.distrust(user());
        QVERIFY(model.isTrusted(user()));
        model.trust(mRoot.filePath("trust"));
        QVERIFY(!model.isTrusted(mRoot.filePath("trust")));

        // Removing an added folder forgets its trust and binding; its files stay.
        write(added + "/keep.py");
        QVERIFY(model.removeFolder(added));
        QVERIFY(!model.isTrusted(added));
        QVERIFY(QFileInfo::exists(added + "/keep.py"));
        QVERIFY(!model.removeFolder(scripts));
        QVERIFY(model.addFolder(added));
        QVERIFY(!model.addFolder(added));
        QVERIFY(!model.addFolder(mRoot.filePath("trust/missing")));
        QVERIFY(!model.isTrusted(added));
    }

    void checkRunNeedsTrust()
    {
        const auto added = folder("checkrun/added");
        FakeHost host;
        registerAlpha(host.pluginSettings);
        host.pluginSettings.values["workspaces"] = QStringList{added};
        EnvironmentModel environments(&host.pluginSettings, base());
        WorkspaceModel model(&host, &environments);
        write(added + "/swmmvis-workspace.json", R"({"name": "Shared"})");
        write(added + "/sub/run.py");
        model.refresh();

        QString environment = "stale", why;
        QVERIFY(!model.checkRun(added + "/sub/run.py", &environment, &why));
        QVERIFY2(why.contains("not trusted") && why.contains("Shared"), qPrintable(why));
        model.trust(added);
        QVERIFY(model.setEnvironment(added, "alpha"));
        QVERIFY(model.checkRun(added + "/sub/run.py", &environment, &why));
        QCOMPARE(environment, QString("alpha"));
        // A script outside every workspace runs where Python runs.
        QVERIFY(model.checkRun(mRoot.filePath("loose.py"), &environment, &why));
        QVERIFY(environment.isEmpty());
        QCOMPARE(model.workspaceOf(added + "/sub/run.py"), added);
    }

    void readsRunConfigurations()
    {
        const auto added = folder("runs/added");
        FakeHost host;
        host.pluginSettings.values["workspaces"] = QStringList{added};
        write(added + "/swmmvis-workspace.json", R"({
            "name": "Harbor Study",
            "runs": [
                {"name": "Report", "script": "report.py", "arguments": ["--days", "3"]},
                {"script": "plain.py"},
                {"name": "no script"},
                {"kind": "coupling", "name": "Tide and Sewer", "driver": "couple.py",
                 "models": {"sewer": "models/sewer.inp"}, "interval": 60,
                 "parameters": {"gain": 2}},
                {"kind": "participant", "driver": "gate.py", "interval": 30}
            ]})");
        EnvironmentModel environments(&host.pluginSettings, base());
        WorkspaceModel model(&host, &environments);

        const auto runs = model.runConfigurations(added);
        QCOMPARE(runs.size(), 4);
        const auto report = runs[0].toMap();
        QCOMPARE(report["kind"].toString(), QString("script"));
        QCOMPARE(report["script"].toString(), added + "/report.py");
        QCOMPARE(report["mode"].toString(), QString("job"));
        QCOMPARE(report["arguments"].toStringList(), (QStringList{"--days", "3"}));
        QCOMPARE(runs[1].toMap()["name"].toString(), QString("plain.py"));

        const auto coupling = runs[2].toMap();
        QCOMPARE(coupling["kind"].toString(), QString("coupling"));
        QCOMPARE(coupling["tool"].toString(), QString("py.coupling.harbor-study.tide-and-sewer"));
        QCOMPARE(coupling["mode"].toString(), QString("isolated"));
        QCOMPARE(coupling["interval"].toDouble(), 60.0);
        QCOMPARE(coupling["models"].toMap()["sewer"].toString(), added + "/models/sewer.inp");
        QCOMPARE(coupling["parameters"].toMap()["gain"].toInt(), 2);

        const auto participant = runs[3].toMap();
        QCOMPARE(participant["kind"].toString(), QString("participant"));
        QCOMPARE(participant["name"].toString(), QString("gate"));
        QCOMPARE(participant["tool"].toString(), QString("py.participant.harbor-study.gate"));
        QCOMPARE(participant["mode"].toString(), QString("interactive"));
        QCOMPARE(participant["interval"].toDouble(), 30.0);
    }

    void fileOperationsStayInsideAWorkspace()
    {
        const auto added = folder("files/added");
        FakeHost host;
        host.pluginSettings.values["workspaces"] = QStringList{added};
        EnvironmentModel environments(&host.pluginSettings, base());
        WorkspaceModel model(&host, &environments);
        QString why;

        const auto file = model.newFile(added, "first.py", &why);
        QCOMPARE(file, added + "/first.py");
        QVERIFY(QFileInfo(file).isFile());
        QVERIFY(model.newFile(added, "first.py", &why).isEmpty());
        QVERIFY2(why.contains("already exists"), qPrintable(why));
        for (const auto &bad : {QString(), QString("."), QString(".."), QString("a/b")}) {
            QVERIFY(model.newFile(added, bad, &why).isEmpty());
            QVERIFY(!why.isEmpty());
        }
        QVERIFY(model.newFile(mRoot.filePath("files"), "outside.py", &why).isEmpty());
        QVERIFY2(why.contains("not in a workspace"), qPrintable(why));

        const auto sub = model.newFolder(added, "lib", &why);
        QVERIFY(QFileInfo(sub).isDir());
        QCOMPARE(model.rename(file, "second.py", &why), added + "/second.py");
        QVERIFY(!QFileInfo::exists(file));
        // The workspace itself is never renamed or trashed here.
        QVERIFY(model.rename(added, "renamed", &why).isEmpty());
        QVERIFY2(why.contains("is a workspace"), qPrintable(why));
        QVERIFY(!model.moveToTrash(added, nullptr, &why));
        QVERIFY(QFileInfo(added).isDir());
    }
};

QTEST_GUILESS_MAIN(TestWorkspaceModel)
#include "test_workspace_model.moc"
