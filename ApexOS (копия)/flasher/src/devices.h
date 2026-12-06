#ifndef APEXOS_DEVICES_H
#define APEXOS_DEVICES_H

#include <QString>
#include <QStringList>
#include <QVector>

// Одно блочное устройство (/dev/sdb, /dev/nvme0n1 ...).
struct BlockDevice {
    QString name;          // "sdb"  — короткое имя, его просим подтвердить
    QString path;          // "/dev/sdb"
    QString model;         // модель из lsblk, может быть пустой
    QString transport;     // usb / sata / nvme / ...
    quint64 bytes = 0;     // размер в байтах
    bool removable = false;
    QStringList mounts;    // точки монтирования самого диска и его разделов
    QStringList partitions;// "/dev/sdb1", ...
    bool holdsSystem = false; // на нём смонтирован /, /boot или /home
};

// Читает `lsblk --json` и возвращает только съёмные (USB/SD) диски.
// Диски с системой помечаются holdsSystem, но тоже возвращаются — вызывающая
// сторона обязана их отфильтровать и показать отдельно.
QVector<BlockDevice> scanBlockDevices(QString *error);

// "16 GiB", "512 MiB"
QString humanSize(quint64 bytes);

// Смонтированные разделы диска (для umount перед записью).
QStringList mountedPartitions(const BlockDevice &dev);

#endif // APEXOS_DEVICES_H
