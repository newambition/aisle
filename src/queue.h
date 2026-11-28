#pragma once

#include <QString>
#include <QVector>

#include "catalog.h"

// Packages marked for install or removal, run together as one transaction.
// Every edit can be undone and redone.
class Queue {
public:
    enum class Action { Install, Remove };
    struct Item {
        QString name;
        Source source = Source::Repo;
        Action action = Action::Install;
        bool operator==(const Item &o) const { return name == o.name && source == o.source && action == o.action; }
    };

    const QVector<Item> &items() const { return m_items; }
    bool isEmpty() const { return m_items.isEmpty(); }
    int indexOf(const QString &name, Source source) const;

    // Marks the package, or unmarks it when it's already marked.
    void toggle(const Item &item);
    void remove(const QString &name, Source source);
    void clear();
    // Drops items without an undo step (after they ran).
    void forget(const QVector<Item> &done);

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void undo();
    void redo();

private:
    void commit(const QVector<Item> &next);

    QVector<Item> m_items;
    QVector<QVector<Item>> m_undo, m_redo;
};
