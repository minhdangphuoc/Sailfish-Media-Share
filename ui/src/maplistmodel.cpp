#include "maplistmodel.h"

MapListModel::MapListModel(const QStringList &roleNames, QObject *parent)
    : QAbstractListModel(parent), m_keys(roleNames)
{
}

int MapListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.count();
}

QVariant MapListModel::data(const QModelIndex &index, int role) const
{
    const int key = role - Qt::UserRole;
    if (!index.isValid() || index.row() >= m_items.count() || key < 0 || key >= m_keys.count())
        return QVariant();
    return m_items.at(index.row()).value(m_keys.at(key));
}

QHash<int, QByteArray> MapListModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    for (int i = 0; i < m_keys.count(); ++i)
        roles.insert(Qt::UserRole + i, m_keys.at(i).toUtf8());
    return roles;
}

void MapListModel::setAll(const QList<QVariantMap> &items)
{
    const int oldCount = m_items.count();
    beginResetModel();
    m_items = items;
    endResetModel();
    if (oldCount != m_items.count())
        emit countChanged();
}

int MapListModel::indexOf(const QString &id) const
{
    for (int i = 0; i < m_items.count(); ++i) {
        if (m_items.at(i).value(QStringLiteral("id")).toString() == id)
            return i;
    }
    return -1;
}

void MapListModel::upsert(const QVariantMap &item)
{
    const int row = indexOf(item.value(QStringLiteral("id")).toString());
    if (row >= 0) {
        m_items[row] = item;
        emit dataChanged(index(row), index(row));
    } else {
        beginInsertRows(QModelIndex(), m_items.count(), m_items.count());
        m_items.append(item);
        endInsertRows();
        emit countChanged();
    }
}

void MapListModel::insert(int row, const QVariantMap &item)
{
    row = qBound(0, row, m_items.count());
    beginInsertRows(QModelIndex(), row, row);
    m_items.insert(row, item);
    endInsertRows();
    emit countChanged();
}

void MapListModel::remove(const QString &id)
{
    const int row = indexOf(id);
    if (row < 0)
        return;
    beginRemoveRows(QModelIndex(), row, row);
    m_items.removeAt(row);
    endRemoveRows();
    emit countChanged();
}

QVariantMap MapListModel::get(int row) const
{
    return row >= 0 && row < m_items.count() ? m_items.at(row) : QVariantMap();
}
