/**
 * @file PythonExtensions.cpp
 * @brief Python extensions (package 2d): discovery, loading and the C++ proxies.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "PythonExtensions.hpp"
#include "PythonSession.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelEvents.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IUiHost.hpp>

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QSet>
#include <QVBoxLayout>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
const char kDisabledKey[] = "extensions/disabled";

QString text(const char *source)
{
    return QCoreApplication::translate("SwmmvisAutomation::PythonExtensions", source);
}
QStringList textLines(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split('\n')
                                          : QStringList();
}
void appendTo(void *context, const char *utf8, size_t size)
{
    static_cast<QByteArray *>(context)->append(utf8, qsizetype(size));
}
QWidget *widgetAt(const QJsonValue &address)
{
    return reinterpret_cast<QWidget *>(quintptr(address.toString().toULongLong()));
}

/** @brief A Python dock: its widget comes from the Python panel's create(). */
class DockProxy final : public IDockPanelFactory
{
public:
    DockProxy(PythonExtensions *owner, ExtensionHost *host, void *python, QString id, QString title,
              int area)
        : mOwner(owner), mHost(host), mPython(python), mId(std::move(id)), mTitle(std::move(title)),
          mArea(Qt::DockWidgetArea(area))
    {
    }
    QString id() const override { return mId; }
    QString title() const override { return mTitle; }
    Qt::DockWidgetArea defaultArea() const override { return mArea; }
    QWidget *create(ExtensionHost *) override
    {
        bool ok = false;
        const auto value = mOwner->callPython(mPython, "create", {}, &ok);
        if (!ok)
            mHost->console()->append(
                "error", text("The Python dock %1 was not made: %2").arg(mId, value.toString()));
        return ok ? widgetAt(value) : nullptr;
    }

private:
    PythonExtensions *mOwner;
    ExtensionHost *mHost;
    void *mPython;
    QString mId;
    QString mTitle;
    Qt::DockWidgetArea mArea;
};

/** @brief A Python preferences page: made, applied and reset by the Python page. */
class PageProxy final : public IPreferencesPageFactory
{
public:
    PageProxy(PythonExtensions *owner, ExtensionHost *host, void *python, QString id, QString title)
        : mOwner(owner), mHost(host), mPython(python), mId(std::move(id)), mTitle(std::move(title))
    {
    }
    QString id() const override { return mId; }
    QString title() const override { return mTitle; }
    QWidget *create(ISettings *) override { return widgetAt(call("create")); }
    void apply() override { call("apply"); }
    void reset() override { call("reset"); }

private:
    QJsonValue call(const char *method)
    {
        bool ok = false;
        const auto value = mOwner->callPython(mPython, method, {}, &ok);
        if (!ok)
            mHost->console()->append("error", text("The Python preferences page %1 failed in "
                                                   "%2: %3")
                                                  .arg(mId, method, value.toString()));
        return ok ? value : QJsonValue();
    }
    PythonExtensions *mOwner;
    ExtensionHost *mHost;
    void *mPython;
    QString mId;
    QString mTitle;
};

/** @brief The plugin's own page: which Python extensions load at the next start. */
class ExtensionsPage final : public IPreferencesPageFactory
{
public:
    ExtensionsPage(PythonExtensions *owner, QString listName)
        : mOwner(owner), mListName(std::move(listName))
    {
    }
    QString id() const override { return QStringLiteral("python-extensions"); }
    QString title() const override { return text("Python extensions"); }
    QWidget *create(ISettings *) override
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        const auto names = mOwner->names();
        auto *intro =
            new QLabel(names.isEmpty() ? text("No Python extensions are installed in the "
                                              "environment Python starts in.")
                                       : text("Checked extensions load when SWMMVis starts. A "
                                              "change takes effect at the next start."),
                       page);
        intro->setWordWrap(true);
        layout->addWidget(intro);
        mList = new QListWidget(page);
        mList->setObjectName(mListName);
        const auto disabled = mOwner->disabled();
        for (const auto &name : names) {
            auto *item =
                new QListWidgetItem(text("%1 (%2)").arg(name, mOwner->status(name)), mList);
            item->setData(Qt::UserRole, name);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(disabled.contains(name) ? Qt::Unchecked : Qt::Checked);
        }
        layout->addWidget(mList, 1);
        return page;
    }
    void apply() override
    {
        for (int row = 0; mList && row < mList->count(); ++row)
            mOwner->setEnabled(mList->item(row)->data(Qt::UserRole).toString(),
                               mList->item(row)->checkState() == Qt::Checked);
    }
    void reset() override
    {
        for (int row = 0; mList && row < mList->count(); ++row)
            mList->item(row)->setCheckState(Qt::Checked);
    }

private:
    PythonExtensions *mOwner;
    QString mListName;
    QPointer<QListWidget> mList;
};
}

PythonExtensions::PythonExtensions(ExtensionHost *host, PythonSession *session,
                                   std::function<QStringList()> sites, QObject *parent)
    : QObject(parent), mHost(host), mSession(session), mSites(std::move(sites)),
      mOwnPage(
          std::make_unique<ExtensionsPage>(this, "ext." + host->pluginId() + ".extensions.list"))
{
}

PythonExtensions::~PythonExtensions()
{
    shutdown();
}

void PythonExtensions::setBridge(swmmvis_bridge_object_call_fn call,
                                 swmmvis_bridge_object_release_fn release)
{
    mCall = call;
    mRelease = release;
}

void PythonExtensions::discover()
{
    mEntries.clear();
    QSet<QString> seen;
    const auto disabledNames = disabled();
    for (const auto &site : mSites ? mSites() : QStringList()) {
        const QDir folder(site);
        for (const auto &info : folder.entryList({"*.dist-info"}, QDir::Dirs, QDir::Name)) {
            QList<QPair<QString, QString>> entries;
            bool inSection = false;
            for (const auto &raw : textLines(folder.filePath(info + "/entry_points.txt"))) {
                const auto line = raw.trimmed();
                if (line.startsWith('['))
                    inSection = line == "[swmmvis.extensions]";
                else if (inSection && line.contains('=') && !line.startsWith('#'))
                    entries.append(
                        {line.section('=', 0, 0).trimmed(), line.section('=', 1).trimmed()});
            }
            if (entries.isEmpty())
                continue;
            QString distribution, version, license;
            for (const auto &line : textLines(folder.filePath(info + "/METADATA"))) {
                if (line.trimmed().isEmpty())
                    break;
                if (line.startsWith("Name:"))
                    distribution = line.mid(5).trimmed();
                else if (line.startsWith("Version:"))
                    version = line.mid(8).trimmed();
                else if (line.startsWith("License:"))
                    license = line.mid(8).trimmed();
            }
            for (const auto &[name, target] : entries) {
                if (name.isEmpty() || seen.contains(name))
                    continue;
                seen << name;
                Entry entry{name, target, distribution, version, license};
                if (disabledNames.contains(name))
                    entry.state = QStringLiteral("disabled");
                mEntries.append(entry);
            }
        }
    }
    emit changed();
}

void PythonExtensions::activate()
{
    QJsonArray enabled;
    const auto lifetime = QString::number(quintptr(mHost->lifetime()));
    for (const auto &entry : std::as_const(mEntries))
        if (entry.state != "disabled")
            enabled.append(QJsonObject{
                {"name", entry.name}, {"target", entry.target}, {"lifetime", lifetime}});
    if (enabled.isEmpty() || !mSession)
        return;
    QString error;
    if (!mSession->ensureStarted())
        error = text("Python did not start; Output says why.");
    else if (!mSession->runSource("__import__('swmmvis.ui', fromlist=['_load'])._load(" +
                                      PythonSession::literal(QString::fromUtf8(
                                          QJsonDocument(enabled).toJson(QJsonDocument::Compact))) +
                                      ")\n",
                                  &error) &&
             error.isEmpty())
        error = text("the extensions could not be loaded");
    for (auto &entry : mEntries)
        if (entry.state == "not loaded" && !error.isEmpty())
            entry.state = "failed: " + error;
    emit changed();
}

QStringList PythonExtensions::names() const
{
    QStringList list;
    for (const auto &entry : mEntries)
        list << entry.name;
    return list;
}

QString PythonExtensions::status(const QString &name) const
{
    for (const auto &entry : mEntries)
        if (entry.name == name)
            return entry.state;
    return {};
}

QStringList PythonExtensions::disabled() const
{
    return mHost->settings()->value(kDisabledKey).toStringList();
}

void PythonExtensions::setEnabled(const QString &name, bool enabled)
{
    auto list = disabled();
    list.removeAll(name);
    if (!enabled)
        list << name;
    list.sort();
    mHost->settings()->setValue(kDisabledKey, list);
    emit changed();
}

QList<ExtensionInfo> PythonExtensions::children(const QString &pluginId) const
{
    QList<ExtensionInfo> list;
    for (const auto &entry : mEntries) {
        ExtensionInfo child;
        child.id = pluginId + ".extension." + entry.name;
        child.caption = entry.name;
        child.description = text("Python extension %1 from %2 %3: %4")
                                .arg(entry.target, entry.distribution, entry.version, entry.state);
        child.version = entry.version;
        child.licenseType = entry.license;
        child.tags = {"python", "extension"};
        list << child;
    }
    return list;
}

bool PythonExtensions::registerUi(const QString &kind, void *python, const QByteArray &spec,
                                  QByteArray *reply)
{
    const auto refuse = [reply](const QString &why) {
        *reply = why.toUtf8();
        return false;
    };
    const auto json = QJsonDocument::fromJson(spec).object();
    const auto id = json["id"].toString();
    auto *ui = mHost->ui();
    if (id.isEmpty())
        return refuse(text("A Python contribution needs an id."));
    if (kind == "action") {
        auto *action =
            reinterpret_cast<QAction *>(quintptr(json["address"].toString().toULongLong()));
        if (!action || !ui->registerAction(id, action))
            return refuse(text("The action %1 was not registered (a duplicate id?).").arg(id));
    } else if (kind == "ribbon") {
        RibbonTabSpec tab;
        tab.id = id;
        tab.title = json["title"].toString();
        for (const auto &value : json["groups"].toArray()) {
            RibbonGroupSpec group;
            group.caption = value.toObject()["caption"].toString();
            for (const auto &action : value.toObject()["actions"].toArray())
                group.actionIds << action.toString();
            tab.groups << group;
        }
        if (!ui->registerRibbonTab(tab))
            return refuse(text("The ribbon tab %1 was not registered.").arg(id));
    } else if (kind == "dock") {
        auto dock = std::make_unique<DockProxy>(this, mHost, python, id, json["title"].toString(),
                                                json["area"].toInt(Qt::RightDockWidgetArea));
        if (!ui->registerDockPanelFactory(dock.get()))
            return refuse(text("The dock %1 was not registered.").arg(id));
        mDocks.push_back(std::move(dock));
    } else if (kind == "preferences") {
        auto page = std::make_unique<PageProxy>(this, mHost, python, id, json["title"].toString());
        if (!ui->registerPreferencesPage(page.get()))
            return refuse(text("The preferences page %1 was not registered.").arg(id));
        mPages.push_back(std::move(page));
    } else if (kind == "selection") {
        mSelectionCallbacks.push_back(python);
        if (!mSubscribed)
            if (auto *events = qobject_cast<IModelEvents *>(mHost->lifetime()))
                mSubscribed =
                    bool(events->subscribe(this, {{EventKind::SelectionChanged}, {}},
                                           [this](const Event &) { onSelectionChanged(); }));
    } else {
        return refuse(text("Unknown kind of Python contribution: %1.").arg(kind));
    }
    mObjects.push_back(python);
    *reply = QJsonDocument(QJsonObject{{"result", id}}).toJson(QJsonDocument::Compact);
    return true;
}

void PythonExtensions::setStatus(const QString &name, const QString &state, const QString &reason)
{
    for (auto &entry : mEntries)
        if (entry.name == name)
            entry.state = reason.isEmpty() ? state : state + ": " + reason;
    emit changed();
}

IPreferencesPageFactory *PythonExtensions::preferencesPage() const
{
    return mOwnPage.get();
}

QJsonValue PythonExtensions::callPython(void *object, const QString &method,
                                        const QJsonObject &arguments, bool *ok) const
{
    *ok = false;
    if (!mCall || !object)
        return text("Python has not started.");
    QByteArray reply;
    const auto encoded = QJsonDocument(arguments).toJson(QJsonDocument::Compact);
    if (mCall(object, method.toUtf8().constData(), encoded.constData(), &appendTo, &reply) != 0)
        return QString::fromUtf8(reply);
    *ok = true;
    return QJsonDocument::fromJson(reply).object()["result"];
}

void PythonExtensions::onSelectionChanged()
{
    QJsonArray selection;
    if (auto *instance = mHost->activeInstance())
        for (const auto &item : instance->selection())
            selection.append(QJsonObject::fromVariantMap(item));
    for (void *callback : mSelectionCallbacks) {
        bool ok = false;
        const auto value =
            callPython(callback, "selection_changed", {{"selection", selection}}, &ok);
        if (!ok)
            mHost->console()->append(
                "error", text("A Python selection callback failed: %1").arg(value.toString()));
    }
}

void PythonExtensions::shutdown()
{
    // The host borrows the factories until they are unregistered; then the Python side goes.
    if (mHost) {
        for (const auto &dock : mDocks)
            mHost->ui()->unregisterDockPanelFactory(dock->id());
        for (const auto &page : mPages)
            mHost->ui()->unregisterPreferencesPage(page->id());
    }
    mDocks.clear();
    mPages.clear();
    mSelectionCallbacks.clear();
    if (mRelease)
        for (void *object : mObjects)
            mRelease(object);
    mObjects.clear();
}
}
