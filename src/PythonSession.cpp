/**
 * @file PythonSession.cpp
 * @brief First-use start of the bundled interpreter and its preflight.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "PythonSession.hpp"

#include "Participants.hpp"
#include "PythonExtensions.hpp"
#include "HostApi.hpp"
#include "Preflight.hpp"
#include "bridge/swmmvis_bridge.h"

#include <sdk/ExtensionHost.hpp>

#include <QJsonArray>
#include <QJsonDocument>
#include <QDir>
#include <QFile>
#include <QThread>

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

void PythonSession::setEnvironmentResolver(std::function<Environment()> resolver)
{
    mResolveEnvironment = std::move(resolver);
}

QString PythonSession::pythonExecutable() const
{
    // Never the base's: before Python starts there is no environment, and no python to give.
    if (mEnvironment.folder.isEmpty())
        return {};
#if defined(_WIN32)
    return mEnvironment.folder + "/Scripts/python.exe";
#else
    return mEnvironment.folder + "/bin/python3";
#endif
}

bool PythonSession::ensureStarted()
{
    if (mState == QLatin1String("not-started") && !start())
        return false;
    if (mState == QLatin1String("disabled")) {
        write("error", tr("Python is disabled: %1").arg(mReason));
        return false;
    }
    return true;
}

bool PythonSession::runSource(const QByteArray &source, QString *error) const
{
    char text[4096] = {};
    const bool ok =
        reinterpret_cast<swmmvis_bridge_run_fn>(mRun)(source.constData(), text, sizeof text) == 0;
    if (!ok && error)
        *error = QString::fromUtf8(text);
    return ok;
}

QByteArray PythonSession::literal(const QString &text)
{
    // A JSON string is a Python string literal.
    const auto array = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    return array.mid(1, array.size() - 2);
}

unsigned long PythonSession::threadIdent() const
{
    return mThreadIdent ? reinterpret_cast<swmmvis_bridge_thread_ident_fn>(mThreadIdent)() : 0;
}

int PythonSession::interrupt(unsigned long threadIdent) const
{
    return mInterrupt ? reinterpret_cast<swmmvis_bridge_interrupt_fn>(mInterrupt)(threadIdent) : 0;
}

QString PythonSession::pythonVersion() const
{
    return mPythonVersion ? QString::fromUtf8(reinterpret_cast<swmmvis_bridge_python_version_fn>(
                                mPythonVersion)())
                          : QString();
}

void PythonSession::writeLine(const QString &level, const QString &text)
{
    if (QThread::currentThread() == thread())
        write(level, text);
    else
        QMetaObject::invokeMethod(
            this, [this, level, text]() { write(level, text); }, Qt::QueuedConnection);
}

void PythonSession::printEngineAbiTag()
{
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
    mThreadIdent = symbol(bridge, "swmmvis_bridge_thread_ident");
    mInterrupt = symbol(bridge, "swmmvis_bridge_interrupt");
    mPythonVersion = symbol(bridge, "swmmvis_bridge_python_version");
    const auto participantCall = reinterpret_cast<swmmvis_bridge_participant_call_fn>(
        symbol(bridge, "swmmvis_bridge_participant_call"));
    const auto participantRelease = reinterpret_cast<swmmvis_bridge_participant_release_fn>(
        symbol(bridge, "swmmvis_bridge_participant_release"));
    const auto objectCall = reinterpret_cast<swmmvis_bridge_object_call_fn>(
        symbol(bridge, "swmmvis_bridge_object_call"));
    const auto objectRelease = reinterpret_cast<swmmvis_bridge_object_release_fn>(
        symbol(bridge, "swmmvis_bridge_object_release"));
    if (!startPython || !markerAbiTag || !engineAbiTag || !mRun || !mDetach || !mThreadIdent ||
        !mInterrupt || !mPythonVersion || !participantCall || !participantRelease || !objectCall ||
        !objectRelease) {
        disable(tr("The bridge library %1 is incomplete.").arg(mLayout.bridge));
        return false;
    }
    const QByteArray home = mLayout.pythonHome.toUtf8();
    // The interpreter is never finalized, so the environment chosen here stays for the session.
    // Python never runs in the base, so without an environment's folder it does not start.
    const auto chosen = mResolveEnvironment ? mResolveEnvironment()
                                            : Environment{{}, {}, tr("no environment was chosen")};
    if (chosen.folder.isEmpty()) {
        disable(tr("Python runs only in an environment made from SWMMVis's own Python, never in "
                   "SWMMVis's own Python, and none can be used: %1.")
                    .arg(chosen.reason));
        return false;
    }
    const QByteArray environment = chosen.folder.toUtf8();
    const swmmvis_bridge_host host{SWMMVIS_BRIDGE_VERSION,
                                   home.constData(),
                                   this,
                                   &PythonSession::receive,
                                   &PythonSession::handleCall,
                                   &PythonSession::runOnGui,
                                   environment.constData(),
                                   &PythonSession::attachParticipant,
                                   &PythonSession::registerUi};
    char error[4096] = {};
    int startedNow = 0;
    if (startPython(&host, &startedNow, error, sizeof error) != 0) {
        disable(QString::fromUtf8(error));
        return false;
    }
    mStarts += startedNow;
    mEnvironment = chosen;
    if (mParticipants)
        mParticipants->setBridge(participantCall, participantRelease);
    if (mExtensions)
        mExtensions->setBridge(objectCall, objectRelease);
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
    mEngineImage = images.engine.size() == 1 ? images.engine.first() : QString();
    const auto result = evaluatePreflight(mHostAbiTag, mMarkerAbiTag, mPythonAbiTag, images);
    if (!result.passed) {
        disable(result.message);
        return false;
    }
    // SWMMVis runs on its own Qt: refuse other Qt bindings, and any PySide6 but the base's.
    if (QString guardError;
        !runSource("__import__('swmmvis._qtguard', fromlist=['install']).install()\n", &guardError))
        write("warning", tr("Foreign Qt bindings are not guarded: %1").arg(guardError));
    mState = QStringLiteral("running");
    emit changed();
    const auto from = QDir::toNativeSeparators(mLayout.pythonHome);
    write("info",
          tr("Python started from %1. Preflight passed: %2")
              .arg(tr("%1 in the environment %2 (%3)")
                       .arg(from, mEnvironment.name, QDir::toNativeSeparators(mEnvironment.folder)),
                   result.message));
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
    static_cast<PythonSession *>(context)->writeLine(QStringLiteral("info"),
                                                     QString::fromUtf8(utf8, qsizetype(size)));
}

int PythonSession::runOnGui(void *context, void (*function)(void *), void *payload)
{
    // A run participant's thread: the GUI thread may be waiting for this run.
    if (Participants::callInProgress())
        return 2;
    auto *session = static_cast<PythonSession *>(context);
    if (QThread::currentThread() == session->thread()) {
        function(payload);
        return 0;
    }
    return QMetaObject::invokeMethod(
               session, [function, payload]() { function(payload); }, Qt::BlockingQueuedConnection)
               ? 0
               : 1;
}

int PythonSession::attachParticipant(void *context, void *participant, double interval,
                                     void (*reply)(void *, const char *, size_t),
                                     void *replyContext)
{
    auto *participants = static_cast<PythonSession *>(context)->mParticipants;
    QByteArray text = "Run participants are unavailable.";
    const bool attached = participants && participants->attach(participant, interval, &text);
    reply(replyContext, text.constData(), size_t(text.size()));
    return attached ? 0 : 1;
}

int PythonSession::registerUi(void *context, const char *kind, void *object, const char *spec,
                              void (*reply)(void *, const char *, size_t), void *replyContext)
{
    auto *extensions = static_cast<PythonSession *>(context)->mExtensions;
    QByteArray text = "Python extensions are unavailable.";
    const bool registered = extensions && extensions->registerUi(QString::fromUtf8(kind), object,
                                                                 QByteArray(spec), &text);
    reply(replyContext, text.constData(), size_t(text.size()));
    return registered ? 0 : 1;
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
