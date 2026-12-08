/**
 * @file FakeProject.hpp
 * @brief An open project for unit tests: an identity, a `.oswp` path and this plugin's data.
 * @details Only what a workspace needs is kept; the map, layers and preview do nothing.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IProject.hpp>

#include <QFileInfo>
#include <QUuid>

namespace SwmmvisAutomation::Testing
{
/** @brief A project saved at a path, holding the plugin's data as the `.oswp` would. */
class FakeProject final : public OpenSWMM::Sdk::IProject
{
public:
    /** @param[in] projectPath The `.oswp` file; its folder is the project's directory. */
    explicit FakeProject(const QString &projectPath) : projectPath(projectPath) {}

    QUuid id() const override { return identity; }
    QString path() const override { return projectPath; }
    QString directory() const override { return QFileInfo(projectPath).absolutePath(); }
    QList<OpenSWMM::Sdk::IModelInstance *> instances() const override { return {}; }
    QJsonObject extensionData() const override { return data; }
    void setExtensionData(const QJsonObject &value) override { data = value; }
    QString autosave(QString * = nullptr) const override { return {}; }
    QString crsWkt() const override { return {}; }
    QString crsAuthority() const override { return {}; }
    bool toLonLat(QPointF, QPointF *) const override { return false; }
    bool fromLonLat(QPointF, QPointF *) const override { return false; }
    QList<QVariantMap> layers() const override { return {}; }
    QString addRasterLayer(const QString &, const QString &, QString * = nullptr) override
    {
        return {};
    }
    QString addFeatureLayer(const QString &, const QString &, QString * = nullptr) override
    {
        return {};
    }
    QJsonObject viewportBoundary(QString * = nullptr) const override { return {}; }
    QList<QVariantMap> polygonLayers() const override { return {}; }
    QList<QVariantMap> boundaryFeatures(const QString &, bool = false, int = 0,
                                        int = 500) const override
    {
        return {};
    }
    QJsonObject boundaryPolygon(const QString &, qint64, QString * = nullptr) const override
    {
        return {};
    }
    bool showPreview(const QJsonObject &, QString * = nullptr) override { return false; }
    void clearPreview() override {}

    QUuid identity = QUuid::createUuid();
    QString projectPath;
    QJsonObject data; ///< This plugin's data in the project, as setExtensionData() left it.
};
}
