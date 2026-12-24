/**
 * @file test_environment_model.cpp
 * @brief EnvironmentModel: Python never runs in the base, and the environment `default` is made
 * on first use when nothing else can be used.
 * @details The base and the environments are folders of files in this test's evidence folder: a
 * base holds its `python`, an environment a `pyvenv.cfg` that names the base's folder and its own
 * `python`, each where the platform's layout puts it. Nothing runs.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EnvironmentModel.hpp"
#include "fakes/FakeSettings.hpp"

#include <QDir>
#include <QFile>
#include <QtTest>

using namespace SwmmvisAutomation;
using Testing::FakeSettings;

class TestEnvironmentModel : public QObject
{
    Q_OBJECT

    QDir mRoot{QStringLiteral(SWMMVIS_TEST_VERIFICATION_DIRECTORY)};

    QString base() const { return mRoot.filePath("base"); }
    static void touch(const QString &path, const QByteArray &text = {})
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }
    /** @brief An environment made from this test's base, as `venv` lays one out. */
    QString environment(const QString &name)
    {
        const auto folder = mRoot.filePath("envs/" + name);
        touch(folder + "/pyvenv.cfg",
              "home = " +
                  QFileInfo(EnvironmentModel::basePythonIn(base())).absolutePath().toUtf8() + "\n");
        touch(EnvironmentModel::pythonIn(folder));
        return folder;
    }

private slots:
    void initTestCase()
    {
        // This test's own folder, rebuilt each run so it shows only this run's files.
        mRoot.removeRecursively();
        QVERIFY(mRoot.mkpath("."));
        touch(EnvironmentModel::basePythonIn(base()));
    }

    void defaultRootIsShortOnWindows()
    {
        // A Windows path stops at 260 characters unless long paths are turned on, so the root
        // there is the short local one, not the application data folder.
        const QString roaming(
            "C:/Users/a/AppData/Roaming/hydrocouple/SWMMVis Stormwater Management Model");
        QCOMPARE(EnvironmentModel::defaultRoot(true, "C:/Users/a/AppData/Local", roaming),
                 QString("C:/Users/a/AppData/Local/SWMMVis/envs"));
        // Without LOCALAPPDATA, and on the other systems, the application data folder.
        QCOMPARE(EnvironmentModel::defaultRoot(true, QString(), roaming), roaming + "/python/envs");
        QCOMPARE(EnvironmentModel::defaultRoot(false, "C:/Users/a/AppData/Local", "/home/a/app"),
                 QString("/home/a/app/python/envs"));
    }

    void defaultIsNeverTheBase()
    {
        FakeSettings fresh;
        QCOMPARE(EnvironmentModel(&fresh, base()).defaultEnvironment(),
                 EnvironmentModel::madeOnFirstUse());
        QCOMPARE(EnvironmentModel::madeOnFirstUse(), QString("default"));

        FakeSettings stored;
        stored.values["defaultEnvironment"] = "base";
        QCOMPARE(EnvironmentModel(&stored, base()).defaultEnvironment(), QString("default"));

        FakeSettings unknown;
        unknown.values["defaultEnvironment"] = "ghost";
        QCOMPARE(EnvironmentModel(&unknown, base()).defaultEnvironment(), QString("default"));

        FakeSettings registered;
        registered.values["environments"] = QVariantMap{{"alpha", environment("alpha")}};
        registered.values["defaultEnvironment"] = "alpha";
        QCOMPARE(EnvironmentModel(&registered, base()).defaultEnvironment(), QString("alpha"));
    }

    void baseCannotBeChosenOrStartedIn()
    {
        FakeSettings settings;
        EnvironmentModel model(&settings, base());
        QVERIFY(!model.setDefaultEnvironment("base"));
        QCOMPARE(model.defaultEnvironment(), QString("default"));
        QString why;
        QVERIFY(!model.canStartIn("base", &why));
        QVERIFY2(why.contains("never runs"), qPrintable(why));
        // The base stays listed, first, as the read-only template environments are made from.
        QCOMPARE(model.nameAt(0), QString("base"));
        QVERIFY(model.data(model.index(0, EnvironmentModel::Reason), Qt::ToolTipRole)
                    .toString()
                    .contains("environments are made from it"));
    }

    void defaultCanBeChosenBeforeItIsMade()
    {
        FakeSettings settings;
        settings.values["environments"] = QVariantMap{{"alpha", environment("alpha")}};
        settings.values["defaultEnvironment"] = "alpha";
        EnvironmentModel model(&settings, base());
        QVERIFY(model.setDefaultEnvironment("default"));
        QCOMPARE(model.defaultEnvironment(), QString("default"));
        QCOMPARE(settings.values["defaultEnvironment"].toString(), QString("default"));
    }

    void removingTheDefaultGoesBackToDefault()
    {
        FakeSettings settings;
        settings.values["environments"] = QVariantMap{{"alpha", environment("alpha")}};
        settings.values["defaultEnvironment"] = "alpha";
        EnvironmentModel model(&settings, base());
        model.remove("alpha");
        QCOMPARE(model.defaultEnvironment(), QString("default"));
    }

    void startEnvironmentFallsBackToDefault()
    {
        FakeSettings settings;
        settings.values["environments"] =
            QVariantMap{{"alpha", environment("alpha")}, {"broken", mRoot.filePath("envs/none")}};
        settings.values["defaultEnvironment"] = "alpha";
        EnvironmentModel model(&settings, base());
        QString warning;
        QCOMPARE(model.startEnvironment({}, &warning), QString("alpha"));
        QVERIFY(warning.isEmpty());
        QCOMPARE(model.startEnvironment("broken", &warning), QString("default"));
        QVERIFY2(warning.contains("broken"), qPrintable(warning));
        QCOMPARE(model.startEnvironment("base", &warning), QString("default"));
        QVERIFY2(warning.contains("base"), qPrintable(warning));
        QVERIFY(model.setDefaultEnvironment("broken"));
        QCOMPARE(model.startEnvironment({}, &warning), QString("default"));
        QVERIFY2(warning.contains("default environment broken"), qPrintable(warning));
        // default itself is chosen without a warning, made or not.
        QVERIFY(model.setDefaultEnvironment("default"));
        QCOMPARE(model.startEnvironment({}, &warning), QString("default"));
        QVERIFY(warning.isEmpty());
    }

    void folderNoteIsForWindowsOnly()
    {
        // The Create dialog says how long the folder is where a path stops at 260 characters.
        const QString folder = "C:/Users/caleb/AppData/Local/SWMMVis/envs/hydro";
        const auto note = EnvironmentModel::folderNote(true, folder);
        QVERIFY2(note.startsWith(QString::number(folder.size()) + " characters."),
                 qPrintable(note));
        QVERIFY2(note.contains("260"), qPrintable(note));
        QVERIFY(EnvironmentModel::folderNote(false, folder).isEmpty());
    }

    void prepareMakesDefaultOnce()
    {
        FakeSettings settings;
        settings.values["environments"] = QVariantMap{{"broken", mRoot.filePath("envs/none")}};
        EnvironmentModel model(&settings, base());
        int made = 0;
        model.setMaker([&](QString *) {
            ++made;
            return model.add("default", environment("default"));
        });
        QString why;
        QVERIFY2(model.prepare("default", &why), qPrintable(why));
        QCOMPARE(made, 1);
        QVERIFY(model.canStartIn("default", &why));
        QVERIFY(model.prepare("default", &why));
        QCOMPARE(made, 1);
        // Only default is made; others and the base are refused as they are.
        QVERIFY(!model.prepare("broken", &why));
        QVERIFY(!why.isEmpty());
        QVERIFY(!model.prepare("base", &why));
        QVERIFY2(why.contains("never runs"), qPrintable(why));
        QCOMPARE(made, 1);
    }

    void prepareReportsWhyDefaultCannotBeMade()
    {
        FakeSettings settings;
        EnvironmentModel model(&settings, base());
        model.setMaker([](QString *why) {
            *why = "the disk is full";
            return false;
        });
        QString why;
        QVERIFY(!model.prepare("default", &why));
        QCOMPARE(why, QString("the disk is full"));
        // Without a maker, default cannot be made: Python does not start, and never in the base.
        EnvironmentModel bare(&settings, base());
        QVERIFY(!bare.prepare("default", &why));
        QVERIFY(!why.isEmpty());
    }

    void prepareRepairsDefaultLinkedToAnotherPython()
    {
#if defined(_WIN32)
        QSKIP("An environment on Windows holds a launcher, not a link.");
#endif
        // An environment's python is a link to the Python that made it. One left on another
        // SWMMVis's Python would run that Python's packages, so it is repaired like a moved one.
        const auto folder = environment("linked");
        const auto python = EnvironmentModel::pythonIn(folder);
        touch(mRoot.filePath("old-swmmvis/bin/python3"));
        QVERIFY(QFile::remove(python));
        QVERIFY(QFile::link(mRoot.filePath("old-swmmvis/bin/python3"), python));
        FakeSettings settings;
        settings.values["environments"] = QVariantMap{{"default", folder}};
        EnvironmentModel model(&settings, base());
        QString why;
        QVERIFY(!model.canStartIn("default", &why));
        QVERIFY2(why.contains("old-swmmvis") && why.contains("repair it"), qPrintable(why));
        int repaired = 0;
        model.setMaker([&](QString *) {
            ++repaired;
            return QFile::remove(python) &&
                   QFile::link(EnvironmentModel::basePythonIn(base()), python);
        });
        QVERIFY2(model.prepare("default", &why), qPrintable(why));
        QCOMPARE(repaired, 1);
    }

    void nameColumnCarriesTagsNotASuffix()
    {
        // The Name column shows the bare name; what the row is (the read-only base, the default,
        // the one Python runs in) is in TagsRole, which the view draws as chips.
        FakeSettings settings;
        settings.values["environments"] =
            QVariantMap{{"alpha", environment("alpha")}, {"beta", environment("beta")}};
        settings.values["defaultEnvironment"] = "alpha";
        EnvironmentModel model(&settings, base());
        model.setActiveEnvironment("alpha");
        const auto tags = [&model](const QString &name) {
            for (int row = 0; row < model.rowCount(); ++row)
                if (model.nameAt(row) == name) {
                    const auto cell = model.index(row, EnvironmentModel::Name);
                    return QPair(cell.data().toString(),
                                 cell.data(EnvironmentModel::TagsRole).toStringList());
                }
            return QPair(QString(), QStringList());
        };
        QCOMPARE(tags("base"), QPair(QString("base"), QStringList{"read-only"}));
        QCOMPARE(tags("alpha"), QPair(QString("alpha"), QStringList{"default", "running"}));
        QCOMPARE(tags("beta"), QPair(QString("beta"), QStringList{}));
        // A screen reader gets the chips as words.
        QCOMPARE(model.index(1, EnvironmentModel::Name).data(Qt::AccessibleTextRole).toString(),
                 QString("alpha (default, running)"));
        // The base's reason no longer repeats what its chip says.
        QCOMPARE(model.index(0, EnvironmentModel::Reason).data().toString(),
                 QString("Shipped with SWMMVis"));
    }

    void choosingAnotherDefaultRedrawsTheNameColumn()
    {
        FakeSettings settings;
        settings.values["environments"] =
            QVariantMap{{"alpha", environment("alpha")}, {"beta", environment("beta")}};
        EnvironmentModel model(&settings, base());
        QSignalSpy redrawn(&model, &QAbstractItemModel::dataChanged);
        QVERIFY(model.setDefaultEnvironment("beta"));
        QCOMPARE(redrawn.count(), 1);
        QCOMPARE(redrawn.first().at(0).toModelIndex().column(), int(EnvironmentModel::Name));
        QCOMPARE(
            model.index(2, EnvironmentModel::Name).data(EnvironmentModel::TagsRole).toStringList(),
            QStringList{"default"});
        // The same choice again changes nothing.
        QVERIFY(model.setDefaultEnvironment("beta"));
        QCOMPARE(redrawn.count(), 1);
        // Removing the default hands the chip back to `default`, so the column is redrawn.
        model.remove("beta");
        QCOMPARE(redrawn.count(), 2);
    }
};

QTEST_GUILESS_MAIN(TestEnvironmentModel)
#include "test_environment_model.moc"
