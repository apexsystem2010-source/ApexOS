// --selftest: проверки без GUI и без записи на устройства.
#include "devices.h"
#include "flashjob.h"

#include "devices.h"

#include <QString>
#include <cstdio>

int runSelftest()
{
    int failures = 0;
    auto check = [&failures](bool ok, const QString &what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.toLocal8Bit().constData());
        if (!ok)
            ++failures;
    };

    std::printf("\n== humanSize ==\n");
    check(humanSize(512) == QLatin1String("512 B"), QStringLiteral("512 B"));
    check(humanSize(1536) == QLatin1String("1.5 KiB"), QStringLiteral("1.5 KiB"));
    check(humanSize(16ULL * 1024 * 1024 * 1024) == QLatin1String("16 GiB"), QStringLiteral("16 GiB"));

    std::printf("\n== аргументы dd ==\n");
    FlashJob::Plan plan;
    plan.isoPath = QStringLiteral("/home/user/мои образы/apex os.img");
    plan.devicePath = QStringLiteral("/dev/sdb");
    plan.blockSize = 4 * 1024 * 1024;
    const QStringList args = FlashJob::ddArgs(plan);
    bool ifOk = false, ofOk = false, bsOk = false, safe = true;
    for (const QString &a : args) {
        if (a == QStringLiteral("if=") + plan.isoPath) ifOk = true;
        if (a == QLatin1String("of=/dev/sdb")) ofOk = true;
        if (a == QLatin1String("bs=4194304")) bsOk = true;
        if (a.contains(';') || a.contains('$') || a.contains('`')) safe = false;
    }
    check(ifOk, QStringLiteral("if= сохраняет путь с пробелами и кириллицей"));
    check(ofOk, QStringLiteral("of= указывает на устройство"));
    check(bsOk, QStringLiteral("bs=4M"));
    check(safe, QStringLiteral("в аргументах нет символов подстановки"));
    check(args.contains(QLatin1String("conv=fsync")), QStringLiteral("conv=fsync перед завершением"));

    std::printf("\n== сканирование устройств ==\n");
    QString error;
    const QVector<BlockDevice> devs = scanBlockDevices(&error);
    check(error.isEmpty(), QStringLiteral("lsblk разобран без ошибок"));
    for (const BlockDevice &d : devs) {
        std::printf("  найдено: %s %s %s system=%d\n",
                    qPrintable(d.path), qPrintable(humanSize(d.bytes)),
                    qPrintable(d.transport), int(d.holdsSystem));
        check(d.path.startsWith(QLatin1String("/dev/")), d.name + QStringLiteral(": путь в /dev"));
        check(d.bytes > 0, d.name + QStringLiteral(": размер известен"));
        check(!d.holdsSystem, d.name + QStringLiteral(": съёмный и не системный"));
    }
    if (devs.isEmpty())
        std::printf("  (съёмных дисков нет — это нормально без флешки)\n");

    std::printf("\n== проверка пароля ==\n");
    const QString spacedPassword = QStringLiteral(" pass\tword ");
    check(FlashJob::normalizePassword(spacedPassword) == spacedPassword.toUtf8() + '\n',
          QStringLiteral("пробелы и табуляция в пароле сохраняются"));
    QString perr;
    check(!FlashJob::verifyPassword(QStringLiteral("definitely-not-the-password-42"), &perr),
          QStringLiteral("неверный пароль отклоняется"));
    std::printf("  ответ sudo: %s\n", qPrintable(perr.left(140)));
    check(!FlashJob::verifyPassword(QString(), &perr), QStringLiteral("пустой пароль отклоняется"));

    std::printf("\nитого ошибок: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
