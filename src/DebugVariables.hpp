/**
 * @file DebugVariables.hpp
 * @brief The variables of the paused frame as a tree: scopes, then values fetched on demand.
 * @details Columns Name, Value and Type. setScopes() makes the frame's scopes (Locals, Globals)
 * the roots; a node whose `variablesReference` is not 0 has children, which are asked for once,
 * when a view expands it (canFetchMore(), fetchMore()), through the fetch given at construction
 * (the session's `variables` request). clear() drops everything, and an answer to an earlier
 * request that arrives afterwards is ignored. GUI thread.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QAbstractItemModel>
#include <QJsonArray>
#include <QString>

#include <functional>
#include <memory>
#include <vector>

namespace SwmmvisAutomation
{
/** @brief The tree of a paused frame's variables. */
class DebugVariables final : public QAbstractItemModel
{
    Q_OBJECT
public:
    enum Column { Name, Value, Type, ColumnCount };
    /** @brief Answers a fetch: the DAP `variables` of a reference, or not ok. */
    using Done = std::function<void(bool ok, const QJsonArray &variables)>;
    /** @brief Asks the adapter for the children of a `variablesReference`. */
    using Fetch = std::function<void(int reference, const Done &done)>;
    /** @brief Create an empty tree. @param[in] fetch How children are asked for. */
    explicit DebugVariables(Fetch fetch, QObject *parent = nullptr);
    ~DebugVariables() override;
    /** @brief Replace everything with a frame's scopes (DAP `scopes`, each with a name and a
     * `variablesReference`). */
    void setScopes(const QJsonArray &scopes);
    /** @brief Drop everything; later answers to earlier fetches are ignored. */
    void clear();
    /** @brief The `variablesReference` of a node, or 0 when it has no children. */
    int reference(const QModelIndex &index) const;

    QModelIndex index(int row, int column, const QModelIndex &parent = {}) const override;
    QModelIndex parent(const QModelIndex &index) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    bool hasChildren(const QModelIndex &parent = {}) const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

private:
    struct Node {
        QString name, value, type;
        int reference = 0;
        bool fetched = false;
        bool fetching = false;
        Node *parent = nullptr;
        std::vector<std::unique_ptr<Node>> children;
        int row() const;
    };
    Node *node(const QModelIndex &index) const;
    QModelIndex indexOf(Node *node) const;

    std::unique_ptr<Node> mRoot;
    Fetch mFetch;
    int mGeneration = 0; ///< Bumped by clear() and setScopes(); older answers are dropped.
};
}
