/**
 * @file DebugVariables.cpp
 * @brief The paused frame's variables; see DebugVariables.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "DebugVariables.hpp"

#include <QJsonObject>

#include <utility>

namespace SwmmvisAutomation
{
int DebugVariables::Node::row() const
{
    if (!parent)
        return 0;
    for (size_t i = 0; i < parent->children.size(); ++i)
        if (parent->children[i].get() == this)
            return int(i);
    return 0;
}

DebugVariables::DebugVariables(Fetch fetch, QObject *parent)
    : QAbstractItemModel(parent), mRoot(std::make_unique<Node>()), mFetch(std::move(fetch))
{
}

DebugVariables::~DebugVariables() = default;

void DebugVariables::setScopes(const QJsonArray &scopes)
{
    beginResetModel();
    ++mGeneration;
    mRoot = std::make_unique<Node>();
    for (const auto &value : scopes) {
        const auto scope = value.toObject();
        auto node = std::make_unique<Node>();
        node->name = scope["name"].toString();
        node->reference = scope["variablesReference"].toInt();
        node->parent = mRoot.get();
        mRoot->children.push_back(std::move(node));
    }
    endResetModel();
}

void DebugVariables::clear()
{
    beginResetModel();
    ++mGeneration;
    mRoot = std::make_unique<Node>();
    endResetModel();
}

int DebugVariables::reference(const QModelIndex &index) const
{
    return node(index)->reference;
}

DebugVariables::Node *DebugVariables::node(const QModelIndex &index) const
{
    return index.isValid() ? static_cast<Node *>(index.internalPointer()) : mRoot.get();
}

QModelIndex DebugVariables::indexOf(Node *node) const
{
    return node == mRoot.get() ? QModelIndex() : createIndex(node->row(), 0, node);
}

QModelIndex DebugVariables::index(int row, int column, const QModelIndex &parent) const
{
    const auto *at = node(parent);
    if (row < 0 || column < 0 || column >= ColumnCount || size_t(row) >= at->children.size())
        return {};
    return createIndex(row, column, at->children[size_t(row)].get());
}

QModelIndex DebugVariables::parent(const QModelIndex &index) const
{
    if (!index.isValid())
        return {};
    return indexOf(node(index)->parent);
}

int DebugVariables::rowCount(const QModelIndex &parent) const
{
    return parent.column() > 0 ? 0 : int(node(parent)->children.size());
}

int DebugVariables::columnCount(const QModelIndex &) const
{
    return ColumnCount;
}

QVariant DebugVariables::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};
    const auto *at = node(index);
    if (role == Qt::DisplayRole || role == Qt::ToolTipRole) {
        switch (index.column()) {
        case Name:
            return at->name;
        case Value:
            return at->value;
        case Type:
            return at->type;
        default:
            break;
        }
    }
    return {};
}

QVariant DebugVariables::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Name:
        return tr("Name");
    case Value:
        return tr("Value");
    case Type:
        return tr("Type");
    default:
        return {};
    }
}

bool DebugVariables::hasChildren(const QModelIndex &parent) const
{
    const auto *at = node(parent);
    if (at == mRoot.get() || at->fetched)
        return !at->children.empty();
    return at->reference > 0; // children the adapter has not been asked for yet
}

bool DebugVariables::canFetchMore(const QModelIndex &parent) const
{
    const auto *at = node(parent);
    return at != mRoot.get() && at->reference > 0 && !at->fetched && !at->fetching;
}

void DebugVariables::fetchMore(const QModelIndex &parent)
{
    if (!canFetchMore(parent) || !mFetch)
        return;
    auto *at = node(parent);
    at->fetching = true;
    const int generation = mGeneration;
    mFetch(at->reference, [this, at, generation](bool ok, const QJsonArray &variables) {
        if (generation != mGeneration)
            return; // the tree was cleared meanwhile; `at` is gone
        at->fetching = false;
        at->fetched = true;
        if (!ok || variables.isEmpty())
            return;
        const auto parentIndex = indexOf(at);
        beginInsertRows(parentIndex, 0, variables.size() - 1);
        for (const auto &value : variables) {
            const auto variable = value.toObject();
            auto child = std::make_unique<Node>();
            child->name = variable["name"].toString();
            child->value = variable["value"].toString();
            child->type = variable["type"].toString();
            child->reference = variable["variablesReference"].toInt();
            child->parent = at;
            at->children.push_back(std::move(child));
        }
        endInsertRows();
    });
}
}
