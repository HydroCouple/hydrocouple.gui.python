/**
 * @file test_preflight.cpp
 * @brief Interpreter-start check: tags, image names and counts, runtime layout.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "Preflight.hpp"
#include "RuntimeLayout.hpp"

#include <QDir>
#include <QFile>
#include <QtTest>

using namespace SwmmvisAutomation;

class TestPreflight : public QObject
{
    Q_OBJECT
    const QString tag = QStringLiteral("openswmm-engine-abi/1:aaa:bbb");
    static LoadedImages oneEngine()
    {
        LoadedImages images;
        images.counted = true;
        images.engine = {QStringLiteral("/app/Frameworks/libopenswmm.engine.6.dylib")};
        images.openMp = {QStringLiteral("/app/Frameworks/libomp.dylib")};
        return images;
    }

private slots:
    void imageNames()
    {
        QVERIFY(isEngineImage("/a/libopenswmm.engine.6.dylib"));
        QVERIFY(isEngineImage("/a/libopenswmm.engine.so.6"));
        QVERIFY(!isEngineImage("/a/libopenswmm.legacy.engine.6.dylib"));
        QVERIFY(!isEngineImage("/a/_solver.cpython-313-darwin.so"));
        QVERIFY(isOpenMpImage("/opt/homebrew/lib/libomp.dylib"));
        QVERIFY(isOpenMpImage("/usr/lib/libgomp.so.1"));
        QVERIFY(isOpenMpImage("C:/a/vcomp140.dll"));
        QVERIFY(!isOpenMpImage("/a/libompx.dylib"));
        QVERIFY(isPythonImage("/r/python/lib/libpython3.13.dylib"));
        QVERIFY(isPythonImage("C:/r/python/python313.dll"));
        QVERIFY(!isPythonImage("/r/python/lib/python3.13/lib-dynload/_ssl.cpython-313-darwin.so"));
    }
    /** R1's conformance test counts a file whose name starts with "libopenswmm.engine.",
     * matched case-sensitively; it does not count on Windows. */
    void engineImageRuleIsR1s()
    {
#if defined(_WIN32)
        QVERIFY(isEngineImage("C:/a/openswmm.engine.dll"));
#else
        QVERIFY(!isEngineImage("/a/openswmm.engine.cpython-313-darwin.so"));
        QVERIFY(!isEngineImage("/a/libOpenSWMM.engine.6.dylib"));
#endif
    }
    void matchingTagAndOneImagePass()
    {
        const auto result = evaluatePreflight(tag, tag, tag, oneEngine());
        QVERIFY2(result.passed, qPrintable(result.message));
        QVERIFY(result.message.contains(tag));
    }
    void differentTagsFailNamingBoth()
    {
        const QString other = QStringLiteral("openswmm-engine-abi/1:ccc:ddd");
        const auto result = evaluatePreflight(tag, tag, other, oneEngine());
        QVERIFY(!result.passed);
        QVERIFY(result.message.contains(tag));
        QVERIFY(result.message.contains(other));
    }
    void differentMarkerFailsNamingBoth()
    {
        const QString other = QStringLiteral("openswmm-engine-abi/1:ccc:ddd");
        const auto result = evaluatePreflight(tag, other, tag, oneEngine());
        QVERIFY(!result.passed);
        QVERIFY(result.message.contains(tag));
        QVERIFY(result.message.contains(other));
        QVERIFY(result.message.contains(QStringLiteral("_external_engine")));
    }
    /** The session imports openswmm.engine only when the marker matches, so a different marker
     * arrives with no bindings tag. */
    void differentMarkerFailsBeforeTheBindingsAreImported()
    {
        const QString other = QStringLiteral("openswmm-engine-abi/1:ccc:ddd");
        const auto result = evaluatePreflight(tag, other, QString(), oneEngine());
        QVERIFY(!result.passed);
        QVERIFY(result.message.contains(other));
        QVERIFY(result.message.contains(QStringLiteral("_external_engine")));
    }
    void missingHostTagFails()
    {
        const auto result = evaluatePreflight({}, tag, tag, oneEngine());
        QVERIFY(!result.passed);
        QVERIFY(result.message.contains(tag));
    }
    void secondEngineImageFails()
    {
        auto images = oneEngine();
        images.engine.append(QStringLiteral("/wheel/openswmm/engine/libopenswmm.engine.6.dylib"));
        const auto result = evaluatePreflight(tag, tag, tag, images);
        QVERIFY(!result.passed);
        QVERIFY(result.message.contains(QStringLiteral("2 engine images")));
        QVERIFY(result.message.contains(images.engine.last()));
    }
    void noEngineImageFails()
    {
        auto images = oneEngine();
        images.engine.clear();
        QVERIFY(!evaluatePreflight(tag, tag, tag, images).passed);
    }
    void secondOpenMpRuntimeFails()
    {
        auto images = oneEngine();
        images.openMp.append(QStringLiteral("/wheel/openswmm/.dylibs/libomp.dylib"));
        const auto result = evaluatePreflight(tag, tag, tag, images);
        QVERIFY(!result.passed);
        QVERIFY(result.message.contains(QStringLiteral("2 OpenMP runtimes")));
    }
    void uncountedImagesFail()
    {
        auto images = oneEngine();
        images.counted = false;
        QVERIFY(!evaluatePreflight(tag, tag, tag, images).passed);
    }
    void thisProcessIsCounted()
    {
        const auto images = loadedImages();
        QVERIFY(images.counted);
        QVERIFY(images.python.isEmpty());
    }
    void layoutBesidePlugin()
    {
        const QString base = QStringLiteral(SWMMVIS_TEST_VERIFICATION_DIRECTORY "/layout");
        QDir(base).removeRecursively();
        QVERIFY(QDir().mkpath(base + "/swmmvis_python/python/lib"));
        const auto layout =
            RuntimeLayout::forPlugin(base + "/libswmmvis_python.so", "lib/libpython3.13.dylib",
                                     "libswmmvis_python_bridge.dylib");
        QCOMPARE(layout.pythonHome, base + "/swmmvis_python/python");
        QCOMPARE(layout.missing(), QStringList({layout.libpython, layout.bridge}));
        for (const auto &path : {layout.libpython, layout.bridge}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QVERIFY(layout.missing().isEmpty());
    }
    /** @brief In a macOS application bundle the runtime is in Contents/Resources, where the
     * bundle's signing seals it, unless a runtime sits beside the plugin. */
    void layoutInBundleResources()
    {
        const QString base = QStringLiteral(SWMMVIS_TEST_VERIFICATION_DIRECTORY "/bundle");
        QDir(base).removeRecursively();
        const QString contents = base + "/SWMMVis.app/Contents";
        const QString plugin = contents + "/MacOS/plugins/gui/libswmmvis_python.so";
        QVERIFY(QDir().mkpath(contents + "/MacOS/plugins/gui"));
        QVERIFY(QDir().mkpath(contents + "/Resources/swmmvis_python/python/lib"));
        auto layout = RuntimeLayout::forPlugin(plugin, "lib/libpython3.13.dylib",
                                               "libswmmvis_python_bridge.dylib");
        QCOMPARE(layout.root, contents + "/Resources/swmmvis_python");
        QCOMPARE(layout.libpython,
                 contents + "/Resources/swmmvis_python/python/lib/libpython3.13.dylib");
        QCOMPARE(layout.bridge,
                 contents + "/Resources/swmmvis_python/libswmmvis_python_bridge.dylib");
        // A runtime beside the plugin comes first.
        QVERIFY(QDir().mkpath(contents + "/MacOS/plugins/gui/swmmvis_python"));
        layout = RuntimeLayout::forPlugin(plugin, "lib/libpython3.13.dylib",
                                          "libswmmvis_python_bridge.dylib");
        QCOMPARE(layout.root, contents + "/MacOS/plugins/gui/swmmvis_python");
        // Outside a bundle, with no runtime at all, the missing files are named beside the plugin.
        layout =
            RuntimeLayout::forPlugin(base + "/plain/libswmmvis_python.so",
                                     "lib/libpython3.13.dylib", "libswmmvis_python_bridge.dylib");
        QCOMPARE(layout.root, base + "/plain/swmmvis_python");
    }
    void currentLibraryIsThisExecutable()
    {
        QCOMPARE(currentLibraryPath(),
                 QFileInfo(QCoreApplication::applicationFilePath()).absoluteFilePath());
    }
};

QTEST_GUILESS_MAIN(TestPreflight)
#include "test_preflight.moc"
