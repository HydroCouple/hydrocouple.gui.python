/**
 * @file PythonSession.hpp
 * @brief The embedded interpreter's state: not started, running or disabled.
 * @details The single source of truth for Python in this window's process; commands and views read
 * it. The interpreter starts on first use and is never finalized or started again (plan C2). On
 * start it loads the bundled libpython with global symbol visibility, then the bridge library,
 * starts the interpreter, reads the bindings' external-engine marker, imports the engine bindings
 * if the marker names the application's engine, and runs the preflight. A failed preflight
 * disables Python for the rest of the session and names the values it compared. Python's calls
 * into the application go to HostApi; RunController runs scripts through runSource().
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include "RuntimeLayout.hpp"

#include <QObject>
#include <QString>

#include <functional>

namespace OpenSWMM::Sdk
{
class IConsole;
}

namespace SwmmvisAutomation
{
class HostApi;
class Participants;
class PythonExtensions;

/** @brief Embedded interpreter state for one plugin instance; GUI thread only. */
class PythonSession final : public QObject
{
    Q_OBJECT
    /** @brief `not-started`, `running` or `disabled`. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** @brief Why Python is disabled; empty otherwise. */
    Q_PROPERTY(QString reason READ reason NOTIFY changed)
    /** @brief Engine ABI tag from the application's manifest. */
    Q_PROPERTY(QString hostAbiTag READ hostAbiTag CONSTANT)
    /** @brief `ENGINE_ABI_TAG` from the bindings' `openswmm/_external_engine.py`, once read. */
    Q_PROPERTY(QString markerAbiTag READ markerAbiTag NOTIFY changed)
    /** @brief `openswmm.engine.abi_tag()` once the bindings are imported. */
    Q_PROPERTY(QString pythonAbiTag READ pythonAbiTag NOTIFY changed)
    /** @brief Engine images counted by the preflight; -1 before it runs. */
    Q_PROPERTY(int engineImages READ engineImages NOTIFY changed)
    /** @brief OpenMP runtimes counted by the preflight; -1 before it runs. */
    Q_PROPERTY(int openMpImages READ openMpImages NOTIFY changed)
    /** @brief Interpreter starts made by this session: 0 or 1. */
    Q_PROPERTY(int starts READ starts NOTIFY changed)
    /** @brief The environment Python runs in, once running; never `base`. */
    Q_PROPERTY(QString environment READ environment NOTIFY changed)
public:
    /** @brief Where Python starts: an environment made from the base runtime, never the base. */
    struct Environment {
        QString name;   ///< The environment's name.
        QString folder; ///< The environment's folder; empty when none can be used.
        QString reason; ///< Why none can be used, when folder is empty.
    };
    /** @brief Create a session that has not started Python.
     * @param[in] layout Runtime paths beside the plugin.
     * @param[in] hostAbiTag ExtensionHost::manifest().engineAbiTag.
     * @param[in] console Borrowed Output channel, valid until detach().
     * @param[in] api Handler of Python's calls into the application, valid until detach().
     * @param[in] parent Owner. */
    PythonSession(RuntimeLayout layout, QString hostAbiTag, OpenSWMM::Sdk::IConsole *console,
                  HostApi *api, QObject *parent = nullptr);
    QString state() const { return mState; }
    QString reason() const { return mReason; }
    QString hostAbiTag() const { return mHostAbiTag; }
    QString markerAbiTag() const { return mMarkerAbiTag; }
    QString pythonAbiTag() const { return mPythonAbiTag; }
    int engineImages() const { return mEngineImages; }
    int openMpImages() const { return mOpenMpImages; }
    int starts() const { return mStarts; }
    QString environment() const { return mEnvironment.name; }
    /** @brief The running environment's folder; empty before Python starts. */
    QString environmentFolder() const { return mEnvironment.folder; }
    /** @brief Choose the environment at the start of Python; asked once, by the first use.
     * @param[in] resolver Returns the environment to start in. Without one, or when it returns no
     * folder, Python does not start: it never runs in the base. */
    void setEnvironmentResolver(std::function<Environment()> resolver);
    /** @brief Where `_swmmvis.attach_participant()` attaches. @param[in] participants Borrowed;
     * outlives the session's Python calls. */
    void setParticipants(Participants *participants) { mParticipants = participants; }
    /** @brief Where `_swmmvis.register_ui()` registers (package 2d). @param[in] extensions
     * Borrowed; outlives the session's Python calls. */
    void setExtensions(PythonExtensions *extensions) { mExtensions = extensions; }
    /** @brief The interpreter for this session's child processes: the running environment's
     * `python`; empty before Python starts (never the base's). */
    QString pythonExecutable() const;
    /** @brief Start Python if it has not started, then have Python print
     * `openswmm.engine.abi_tag()` to Output. A disabled session prints why instead. */
    void printEngineAbiTag();
    /** @brief Start Python if it has not started. GUI thread.
     * @return True when Python is running; otherwise Output says why. */
    bool ensureStarted();
    /** @brief Execute Python source in `__main__` on the calling thread; any thread, once running.
     * @param[in] source UTF-8 source. @param[out] error Exception text on failure.
     * @return True without an exception. */
    bool runSource(const QByteArray &source, QString *error) const;
    /** @brief A Python string literal of text, for source passed to runSource(). */
    static QByteArray literal(const QString &text);
    /** @brief Python's identity of the calling thread, for interrupt(). */
    unsigned long threadIdent() const;
    /** @brief Raise KeyboardInterrupt in the Python code on one thread.
     * @return Number of threads it was raised in. */
    int interrupt(unsigned long threadIdent) const;
    /** @brief `sys.version` once running. */
    QString pythonVersion() const;
    /** @brief The engine image the preflight found, once running. */
    QString engineImage() const { return mEngineImage; }
    /** @brief The runtime this session starts. */
    const RuntimeLayout &layout() const { return mLayout; }
    /** @brief Append a line to Output; any thread. */
    void writeLine(const QString &level, const QString &text);
    /** @brief Stop Python from calling into this plugin; call before the plugin unloads. */
    void detach();

signals:
    /** @brief A property changed. */
    void changed();

private:
    bool start();
    void disable(const QString &reason);
    void write(const QString &level, const QString &text);
    static void receive(void *context, const char *utf8, size_t size);
    static int handleCall(void *context, const char *method, const char *arguments, size_t size,
                          void (*reply)(void *, const char *, size_t), void *replyContext);
    static int runOnGui(void *context, void (*function)(void *), void *payload);
    static int attachParticipant(void *context, void *participant, double interval,
                                 void (*reply)(void *, const char *, size_t), void *replyContext);
    static int registerUi(void *context, const char *kind, void *object, const char *spec,
                          void (*reply)(void *, const char *, size_t), void *replyContext);

    RuntimeLayout mLayout;
    QString mHostAbiTag;
    OpenSWMM::Sdk::IConsole *mConsole = nullptr;
    HostApi *mApi = nullptr;
    Participants *mParticipants = nullptr;
    PythonExtensions *mExtensions = nullptr;
    QString mEngineImage;
    QString mState = QStringLiteral("not-started");
    QString mReason;
    QString mMarkerAbiTag;
    QString mPythonAbiTag;
    int mEngineImages = -1;
    int mOpenMpImages = -1;
    int mStarts = 0;
    std::function<Environment()> mResolveEnvironment;
    Environment mEnvironment;
    void *mRun = nullptr;           ///< swmmvis_bridge_run_fn once started.
    void *mDetach = nullptr;        ///< swmmvis_bridge_detach_fn once started.
    void *mThreadIdent = nullptr;   ///< swmmvis_bridge_thread_ident_fn once started.
    void *mInterrupt = nullptr;     ///< swmmvis_bridge_interrupt_fn once started.
    void *mPythonVersion = nullptr; ///< swmmvis_bridge_python_version_fn once started.
};
}
