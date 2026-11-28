#include "queue.h"

int Queue::indexOf(const QString &name, Source source) const {
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].name == name && m_items[i].source == source)
            return i;
    return -1;
}

void Queue::commit(const QVector<Item> &next) {
    if (next == m_items)
        return;
    m_undo << m_items;
    m_redo.clear();
    m_items = next;
}

void Queue::toggle(const Item &item) {
    QVector<Item> next = m_items;
    const int i = indexOf(item.name, item.source);
    if (i >= 0)
        next.removeAt(i);
    else
        next << item;
    commit(next);
}

void Queue::remove(const QString &name, Source source) {
    QVector<Item> next = m_items;
    const int i = indexOf(name, source);
    if (i < 0)
        return;
    next.removeAt(i);
    commit(next);
}

void Queue::clear() {
    commit({});
}

void Queue::forget(const QVector<Item> &done) {
    for (const Item &item : done)
        m_items.removeAll(item);
    m_undo.clear();
    m_redo.clear();
}

void Queue::undo() {
    if (m_undo.isEmpty())
        return;
    m_redo << m_items;
    m_items = m_undo.takeLast();
}

void Queue::redo() {
    if (m_redo.isEmpty())
        return;
    m_undo << m_items;
    m_items = m_redo.takeLast();
}
