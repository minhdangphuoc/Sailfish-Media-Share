#ifndef MAPLISTMODEL_H
#define MAPLISTMODEL_H

#include <QAbstractListModel>
#include <QVariantMap>

// List model of QVariantMaps keyed by the "id" field. Roles are the map keys
// given at construction; role names are what QML delegates see.
class MapListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    explicit MapListModel(const QStringList &roleNames, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setAll(const QList<QVariantMap> &items);
    void upsert(const QVariantMap &item);
    // Adds a new item at the given row (0 = top); upsert() appends new items at the end.
    void insert(int row, const QVariantMap &item);
    void remove(const QString &id);
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE int indexOf(const QString &id) const;

signals:
    void countChanged();

private:
    QStringList m_keys;
    QList<QVariantMap> m_items;
};

#endif
