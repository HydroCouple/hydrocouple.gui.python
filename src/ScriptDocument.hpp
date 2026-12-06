/**
 * @file ScriptDocument.hpp
 * @brief The editor's models: one ScriptDocument per open file, kept by DocumentRegistry.
 * @details A document holds a file's text, whether it differs from the file, and the problems the
 * last check found. Editor views show documents and come and go with their models; a document
 * stays until SWMMVis ends, so a view closed with its model loses no edits: opening the file again
 * shows the same text.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>

class QTextDocument;

namespace SwmmvisAutomation
{
/** @brief One open file; GUI thread. */
class ScriptDocument final : public QObject
{
    Q_OBJECT
public:
    /** @brief Create an empty document for path. @param[in] path Absolute file path.
     * @param[in] parent Owner. */
    ScriptDocument(QString path, QObject *parent = nullptr);
    QString path() const { return mPath; }
    /** @brief The text; views show it and edit it. */
    QTextDocument *document() const { return mDocument; }
    /** @brief The text differs from the file. */
    bool isDirty() const;
    /** @brief Read the file. @param[out] error Why not. @return False if it cannot be read. */
    bool load(QString *error);
    /** @brief Write the text to the file. @param[out] error Why not. @return False on failure. */
    bool save(QString *error);
    /** @brief The last check's problems: maps of `line`, `column`, `endLine`, `endColumn` (one-based),
     * `code` and `message`. */
    QVariantList diagnostics() const { return mDiagnostics; }
    void setDiagnostics(const QVariantList &diagnostics);

signals:
    /** @brief diagnostics() changed. */
    void diagnosticsChanged();

private:
    QString mPath;
    QTextDocument *mDocument = nullptr;
    QVariantList mDiagnostics;
};

/** @brief The open documents by file; objectName `ext.<id>.documents`; GUI thread. */
class DocumentRegistry final : public QObject
{
    Q_OBJECT
public:
    explicit DocumentRegistry(QObject *parent = nullptr);
    /** @brief The file's document, read now if it is not open. @param[out] error Why not.
     * @return Null when the file cannot be read. */
    ScriptDocument *open(const QString &path, QString *error);
    /** @brief The file's document if it is open; null otherwise. */
    ScriptDocument *find(const QString &path) const;
    /** @brief The open documents' paths. */
    Q_INVOKABLE QStringList paths() const;
    /** @brief An open document's text; empty when it is not open. */
    Q_INVOKABLE QString text(const QString &path) const;
    Q_INVOKABLE bool isDirty(const QString &path) const;
    /** @brief An open document's problems; see ScriptDocument::diagnostics(). */
    Q_INVOKABLE QVariantList diagnostics(const QString &path) const;
    /** @brief The key a file is kept under: its canonical path, or its clean absolute path. */
    static QString identity(const QString &path);

private:
    QHash<QString, ScriptDocument *> mDocuments;
};
}
