#include "devices.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

static QString findmntSource(const QString &target)
{
    QProcess p;
    p.start(QStringLiteral("findmnt"),
            {QStringLiteral("-n"), QStringLiteral("-o"), QStringLiteral("SOURCE"),
             QStringLiteral("--target"), target});
    if (!p.waitForFinished(3000) || p.exitCode() != 0)
        return {};
    return QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
}

QString humanSize(quint64 bytes)
{
    const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1024.0 && u < 4) {
        v /= 1024.0;
        ++u;
    }
    return u == 0 ? QStringLiteral("%1 %2").arg(bytes).arg(units[u])
                  : QStringLiteral("%1 %2").arg(QString::number(v, 'f', v < 10 ? 1 : 0))
                                         .arg(units[u]);
}

QStringList mountedPartitions(const BlockDevice &dev)
{
    QStringList out;
    for (const QString &part : dev.partitions) {
        QProcess p;
        p.start(QStringLiteral("findmnt"),
                {QStringLiteral("-n"), QStringLiteral("-o"), QStringLiteral("SOURCE")});
        if (!p.waitForFinished(3000) || p.exitCode() != 0)
            continue;
        const QString all = QString::fromLocal8Bit(p.readAllStandardOutput());
        if (all.contains(part))
            out << part;
    }
    // Диск без таблицы разделов может быть смонтирован целиком.
    if (dev.mounts.size() > 0 && !out.contains(dev.path))
        out << dev.path;
    return out;
}

QVector<BlockDevice> scanBlockDevices(QString *error)
{
    QVector<BlockDevice> result;

    QProcess p;
    p.start(QStringLiteral("lsblk"),
            {QStringLiteral("-J"), QStringLiteral("-b"), QStringLiteral("-o"),
             QStringLiteral("NAME,PATH,SIZE,TYPE,RM,TRAN,MODEL,MOUNTPOINTS")});
    if (!p.waitForFinished(5000)) {
        if (error) *error = QStringLiteral("lsblk не ответил");
        return result;
    }
    if (p.exitCode() != 0) {
        if (error) *error = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        return result;
    }

    QJsonParseError perr{};
    const QJsonDocument doc = QJsonDocument::fromJson(p.readAllStandardOutput(), &perr);
    if (perr.error != QJsonParseError::NoError) {
        if (error) *error = perr.errorString();
        return result;
    }

    // Куда смонтированы системные точки — такие диски трогать нельзя.
    const QStringList critical = {QStringLiteral("/"), QStringLiteral("/boot"),
                                  QStringLiteral("/home"), QStringLiteral("/var")};
    QStringList systemSources;
    for (const QString &t : critical) {
        const QString s = findmntSource(t);
        if (!s.isEmpty())
            systemSources << s;
    }

    const QJsonArray devices = doc.object().value(QStringLiteral("blockdevices")).toArray();
    for (const QJsonValue &v : devices) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("type")).toString() != QLatin1String("disk"))
            continue;

        BlockDevice dev;
        dev.name = o.value(QStringLiteral("name")).toString();
        dev.path = o.value(QStringLiteral("path")).toString();
        dev.model = o.value(QStringLiteral("model")).toString().trimmed();
        dev.transport = o.value(QStringLiteral("tran")).toString();
        dev.bytes = quint64(o.value(QStringLiteral("size")).toDouble());
        dev.removable = o.value(QStringLiteral("rm")).toBool();
        if (dev.path.isEmpty())
            dev.path = QStringLiteral("/dev/") + dev.name;

        for (const QJsonValue &m : o.value(QStringLiteral("mountpoints")).toArray()) {
            if (m.isString() && !m.toString().isEmpty())
                dev.mounts << m.toString();
        }

        const QJsonArray kids = o.value(QStringLiteral("children")).toArray();
        for (const QJsonValue &k : kids) {
            const QJsonObject ko = k.toObject();
            const QString kpath = ko.value(QStringLiteral("path")).toString();
            if (!kpath.isEmpty())
                dev.partitions << kpath;
            for (const QJsonValue &m : ko.value(QStringLiteral("mountpoints")).toArray()) {
                if (m.isString() && !m.toString().isEmpty())
                    dev.mounts << m.toString();
            }
        }

        for (const QString &src : systemSources) {
            if (src == dev.path || src.startsWith(dev.path)) {
                dev.holdsSystem = true;
                break;
            }
        }

        // Интересуют только съёмные носители: USB-флешки, SD-карты.
        const bool usb = dev.transport == QLatin1String("usb");
        const bool sd = dev.transport == QLatin1String("mmc") || dev.transport == QLatin1String("sdio");
        if (!(usb || sd || dev.removable))
            continue;

        result << dev;
    }
    return result;
}
