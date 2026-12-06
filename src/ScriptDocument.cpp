/**
 * @file ScriptDocument.cpp
 * @brief Open files and their registry; see ScriptDocument.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "ScriptDocument.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPlainTextDocumentLayout>
#include <QSaveFile>
#include <QTextDocument>

namespace SwmmvisAutomation
{
ScriptDocument::ScriptDocument(QString path, QObject *parent)
    : QObject(parent), mPath(std::move(path)), mDocument(new QTextDocument(this))
{
    mDocument->setDocumentLayout(new QPlainTextDocumentLayout(mDocument));
}

bool ScriptDocument::isDirty() const
{
    return mDocument->isModified();
}

bool ScriptDocument::load(QString *error)
{
    QFile file(mPath);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return false;
    }
    mDocument->setPlainText(QString::fromUtf8(file.readAll()));
    mDocument->setModified(false);
    return true;
}

bool ScriptDocument::save(QString *error)
{
    QSaveFile file(mPath);
    if (!file.open(QIODevice::WriteOnly) || file.write(mDocument->toPlainText().toUtf8()) < 0 ||
        !file.commit()) {
        *error = file.errorString();
        return false;
    }
    mDocument->setModified(false);
    return true;
}

void ScriptDocument::setDiagnostics(const QVariantList &diagnostics)
{
    mDiagnostics = diagnostics;
    emit diagnosticsChanged();
}

DocumentRegistry::DocumentRegistry(QObject *parent) : QObject(parent) {}

QString DocumentRegistry::identity(const QString &path)
{
    const QFileInfo info(path);
    const auto canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : canonical;
}

ScriptDocument *DocumentRegistry::open(const QString &path, QString *error)
{
    if (auto *document = find(path))
        return document;
    auto *document = new ScriptDocument(QDir::cleanPath(QFileInfo(path).absoluteFilePath()), this);
    if (!document->load(error)) {
        delete document;
        return nullptr;
    }
    mDocuments.insert(identity(path), document);
    return document;
}

ScriptDocument *DocumentRegistry::find(const QString &path) const
{
    return mDocuments.value(identity(path));
}

QStringList DocumentRegistry::paths() const
{
    QStringList result;
    for (auto *document : mDocuments)
        result << document->path();
    return result;
}

QString DocumentRegistry::text(const QString &path) const
{
    auto *document = find(path);
    return document ? document->document()->toPlainText() : QString();
}

bool DocumentRegistry::isDirty(const QString &path) const
{
    auto *document = find(path);
    return document && document->isDirty();
}

QVariantList DocumentRegistry::diagnostics(const QString &path) const
{
    auto *document = find(path);
    return document ? document->diagnostics() : QVariantList();
}
}
