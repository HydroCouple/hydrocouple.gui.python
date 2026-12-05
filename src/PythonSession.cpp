/**
 * @file PythonSession.cpp
 * @brief First-use start of the bundled interpreter and its preflight.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "PythonSession.hpp"
#include "HostApi.hpp"
#include "Preflight.hpp"
#include "bridge/swmmvis_bridge.h"

#include <sdk/ExtensionHost.hpp>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopedValueRollback>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace SwmmvisAutomation
{
namespace
{
/** @brief Load a library; never unloaded, since the interpreter is never finalized. */
void *openLibrary(const QString &path, bool global, QString *error)
{
#if defined(_WIN32)
    Q_UNUSED(global)
    const auto native = QDir::toNativeSeparators(path);
    HMODULE library = LoadLibraryExW(reinterpret_cast<LPCWSTR>(native.utf16()), nullptr,
                                     LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!library)
        *error = QStringLiteral("LoadLibraryEx error %1").arg(GetLastError());
    return library;
#else
    void *library =
        dlopen(QFile::encodeName(path).constData(), RTLD_NOW | (global ? RTLD_GLOBAL : RTLD_LOCAL));
    if (!library)
        *error = QString::fromLocal8Bit(dlerror());
    return library;
#endif
}
void *symbol(void *library, const char *name)
{
#if defined(_WIN32)
    return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(library), name));
#else
    return dlsym(library, name);
#endif
}
}

PythonSession::PythonSession(RuntimeLayout layout, QString hostAbiTag,
                             OpenSWMM::Sdk::IConsole *console, HostApi *api, QObject *parent)
    : QObject(parent), mLayout(std::move(layout)), mHostAbiTag(std::move(hostAbiTag)),
      mConsole(console), mApi(api)
{
}

bool PythonSession::runFile(const QString &path)
{
    if (mBusy) {
        write("error", tr("Python is busy; %1 did not run.").arg(QDir::toNativeSeparators(path)));
        return false;
    }
    if (mState == QLatin1String("not-started") && !start())
        return false;
    if (mState == QLatin1String("disabled")) {
        write("error", tr("Python is disabled: %1").arg(mReason));
        return false;
    }
    const QScopedValueRollback busy(mBusy, true);
    // A JSON string is a Python string literal.
    const auto literal = QJsonDocument(QJsonArray{path}).toJson(QJsonDocument::Compact);
    const QByteArray source = "import swmmvis._runner\nswmmvis._runner.run_file(" +
                              literal.mid(1, literal.size() - 2) + ")\n";
    char error[4096] = {};
    const bool ok =
        reinterpret_cast<swmmvis_bridge_run_fn>(mRun)(source.constData(), error, sizeof error) == 0;
    if (!ok)
        write("error",
              tr("%1 failed: %2").arg(QDir::toNativeSeparators(path), QString::fromUtf8(error)));
    if (const int open = mApi ? mApi->closeScopes() : 0)
        write("warning", tr("%1 left %2 engine scope(s) open; they were ended and edits rolled "
                            "back.")
                             .arg(QDir::toNativeSeparators(path))
                             .arg(open));
    return ok;
}

void PythonSession::printEngineAbiTag()
{
    if (mBusy) {
        write("error", tr("Python is busy running a script."));
        return;
    }
    if (mState == QLatin1String("not-started") && !start())
        return;
    if (mState == QLatin1String("disabled")) {
        write("error", tr("Python is disabled: %1").arg(mReason));
        return;
    }
    char error[4096] = {};
    const auto run = reinterpret_cast<swmmvis_bridge_run_fn>(mRun);
    if (run("import _swmmvis, openswmm.engine\n"
            "_swmmvis.write('openswmm.engine.abi_tag(): ' + openswmm.engine.abi_tag())\n",
            error, sizeof error) != 0)
        write("error", tr("Python failed: %1").arg(QString::fromUtf8(error)));
}

void PythonSession::detach()
{
    if (mDetach)
        reinterpret_cast<swmmvis_bridge_detach_fn>(mDetach)();
    mConsole = nullptr;
    mApi = nullptr;
}

bool PythonSession::start()
{
    const auto missing = mLayout.missing();
    if (!missing.isEmpty()) {
        disable(tr("The bundled Python runtime is incomplete; missing: %1")
                    .arg(missing.join(QStringLiteral(", "))));
        return false;
    }
    QString loadError;
    // libpython first, with global visibility: extension modules look up its symbols when they
    // load. The bridge's own reference to it then binds to this image.
    if (!openLibrary(mLayout.libpython, true, &loadError)) {
        disable(tr("Cannot load %1: %2").arg(mLayout.libpython, loadError));
        return false;
    }
    void *bridge = openLibrary(mLayout.bridge, false, &loadError);
    if (!bridge) {
        disable(tr("Cannot load %1: %2").arg(mLayout.bridge, loadError));
        return false;
    }
    const auto startPython =
        reinterpret_cast<swmmvis_bridge_start_fn>(symbol(bridge, "swmmvis_bridge_start"));
    const auto markerAbiTag = reinterpret_cast<swmmvis_bridge_marker_abi_tag_fn>(
        symbol(bridge, "swmmvis_bridge_marker_abi_tag"));
    const auto engineAbiTag = reinterpret_cast<swmmvis_bridge_engine_abi_tag_fn>(
        symbol(bridge, "swmmvis_bridge_engine_abi_tag"));
    mRun = symbol(bridge, "swmmvis_bridge_run");
    mDetach = symbol(bridge, "swmmvis_bridge_detach");
    if (!startPython || !markerAbiTag || !engineAbiTag || !mRun || !mDetach) {
        disable(tr("The bridge library %1 is incomplete.").arg(mLayout.bridge));
        return false;
    }
    const QByteArray home = mLayout.pythonHome.toUtf8();
    const swmmvis_bridge_host host{SWMMVIS_BRIDGE_VERSION, home.constData(), this,
                                   &PythonSession::receive, &PythonSession::handleCall};
    char error[4096] = {};
    int startedNow = 0;
    if (startPython(&host, &startedNow, error, sizeof error) != 0) {
        disable(QString::fromUtf8(error));
        return false;
    }
    mStarts += startedNow;
    char tag[1024] = {};
    if (markerAbiTag(tag, sizeof tag, error, sizeof error) != 0) {
        disable(QString::fromUtf8(error));
        return false;
    }
    mMarkerAbiTag = QString::fromUtf8(tag);
    // Import the bindings only for a matching marker, so bindings built for another engine never
    // load their extensions into this process.
    if (mMarkerAbiTag == mHostAbiTag) {
        if (engineAbiTag(tag, sizeof tag, error, sizeof error) != 0) {
            disable(tr("The engine bindings did not load: %1").arg(QString::fromUtf8(error)));
            return false;
        }
        mPythonAbiTag = QString::fromUtf8(tag);
    }
    const auto images = loadedImages();
    mEngineImages = images.counted ? int(images.engine.size()) : -1;
    mOpenMpImages = images.counted ? int(images.openMp.size()) : -1;
    const auto result = evaluatePreflight(mHostAbiTag, mMarkerAbiTag, mPythonAbiTag, images);
    if (!result.passed) {
        disable(result.message);
        return false;
    }
    mState = QStringLiteral("running");
    emit changed();
    write("info", tr("Python started from %1. Preflight passed: %2")
                      .arg(QDir::toNativeSeparators(mLayout.pythonHome), result.message));
    return true;
}

void PythonSession::disable(const QString &reason)
{
    mState = QStringLiteral("disabled");
    mReason = reason;
    emit changed();
    write("error", tr("Python is disabled: %1").arg(reason));
}

void PythonSession::write(const QString &level, const QString &text)
{
    if (mConsole)
        mConsole->append(level, text);
}

void PythonSession::receive(void *context, const char *utf8, size_t size)
{
    static_cast<PythonSession *>(context)->write(QStringLiteral("info"),
                                                 QString::fromUtf8(utf8, qsizetype(size)));
}

int PythonSession::handleCall(void *context, const char *method, const char *arguments, size_t size,
                              void (*reply)(void *, const char *, size_t), void *replyContext)
{
    auto *api = static_cast<PythonSession *>(context)->mApi;
    QByteArray text = "SWMMVis Automation is shutting down";
    const int status =
        api ? api->call(QString::fromUtf8(method), QByteArray(arguments, qsizetype(size)), &text)
            : int(HostApi::Refused);
    reply(replyContext, text.constData(), size_t(text.size()));
    return status;
}
}
