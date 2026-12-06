#include "devices.h"
#include "flashjob.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QString>

namespace {
constexpr int kDefaultBlockSize = 4 * 1024 * 1024;
}

FlashJob::FlashJob(QObject *parent) : QObject(parent) {}

FlashJob::~FlashJob()
{
    stopProcess();
}

bool FlashJob::isRunning() const
{
    return m_proc != nullptr;
}

// QLineEdit уже не содержит переводов строк. Пароль передаём без изменений:
// даже пробелы по краям могут быть его частью. Завершающий '\n' нужен sudo -S.
QByteArray FlashJob::normalizePassword(const QString &password)
{
    return password.toUtf8() + '\n';
}

bool FlashJob::verifyPassword(const QString &password, QString *error)
{
    QProcess p;
    // -k сбрасывает кэш sudo, чтобы пароль проверялся по-настоящему, а не брался
    // из свежего timestamp. -S читает пароль из stdin.
    p.start(QStringLiteral("sudo"),
            {QStringLiteral("-S"), QStringLiteral("-k"), QStringLiteral("-p"), QString(),
             QStringLiteral("-v")});
    if (!p.waitForStarted(3000)) {
        if (error) *error = QStringLiteral("sudo не запустился");
        return false;
    }
    p.write(normalizePassword(password));
    p.closeWriteChannel();
    if (!p.waitForFinished(8000)) {
        p.kill();
        p.waitForFinished();
        if (error) {
            QString err = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
            *error = err.isEmpty() ? QStringLiteral("истекло время ожидания sudo")
                                   : QStringLiteral("истекло время ожидания sudo: %1").arg(err);
        }
        return false;
    }
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
        return true;
    if (error) {
        QString err = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        if (err.isEmpty())
            err = QStringLiteral("sudo отказал (код %1)").arg(p.exitCode());
        *error = err;
    }
    return false;
}

QStringList FlashJob::ddArgs(const Plan &plan)
{
    return {QStringLiteral("if=") + plan.isoPath,
            QStringLiteral("of=") + plan.devicePath,
            QStringLiteral("bs=") + QString::number(plan.blockSize),
            QStringLiteral("conv=fsync"),
            QStringLiteral("iflag=fullblock"),
            QStringLiteral("status=progress")};
}

void FlashJob::start(const Plan &plan, const QString &password)
{
    if (m_proc)
        return;

    m_plan = plan;
    m_password = password;
    m_passwordRejected = false;
    m_cancelled = false;
    m_pending.clear();
    m_step = 0;
    m_clock.start();

    if (m_plan.isoPath.isEmpty() || m_plan.devicePath.isEmpty()) {
        fail(QStringLiteral("не выбраны образ и устройство"));
        return;
    }
    if (!QFileInfo::exists(m_plan.isoPath)) {
        fail(QStringLiteral("нет образа %1").arg(m_plan.isoPath));
        return;
    }
    if (!m_plan.devicePath.startsWith(QLatin1String("/dev/"))) {
        fail(QStringLiteral("устройство должно быть /dev/..."));
        return;
    }
    if (m_plan.isoBytes <= 0 || m_plan.deviceBytes <= 0) {
        fail(QStringLiteral("неизвестный размер образа или устройства"));
        return;
    }
    // Защита от самоуничтожения: образ не должен быть больше носителя.
    if (m_plan.isoBytes > m_plan.deviceBytes) {
        fail(QStringLiteral("образ %1 больше устройства %2")
                 .arg(humanSize(m_plan.isoBytes), humanSize(m_plan.deviceBytes)));
        return;
    }
    if (m_plan.blockSize <= 0)
        m_plan.blockSize = kDefaultBlockSize;

    m_steps.clear();
    if (!m_plan.toUmount.isEmpty())
        m_steps << QStringLiteral("umount");
    m_steps << QStringLiteral("dd") << QStringLiteral("sync");

    nextStep();
}

void FlashJob::stopProcess()
{
    if (!m_proc)
        return;
    m_proc->blockSignals(true);
    m_proc->kill();
    m_proc->waitForFinished(3000);
    delete m_proc;
    m_proc = nullptr;
}

void FlashJob::nextStep()
{
    if (m_step >= m_steps.size()) {
        succeed();
        return;
    }

    const QString what = m_steps.at(m_step);
    // Все шаги идут через sudo: dd пишет прямо в /dev, umount и sync — тоже root.
    // Раньше в argv случайно попадали sudo-флаги (-S -p), и dd получал «-S».
    QStringList args{QStringLiteral("-S"), QStringLiteral("-p"), QString()};
    QString shown;   // что печатаем в журнал: просто команда без sudo-флагов

    if (what == QLatin1String("umount")) {
        args << QStringLiteral("umount") << QStringLiteral("-f") << QStringLiteral("--");
        args << m_plan.toUmount;
        shown = QStringLiteral("umount -f -- ") + m_plan.toUmount.join(' ');
    } else if (what == QLatin1String("dd")) {
        args << QStringLiteral("dd") << ddArgs(m_plan);
        shown = QStringLiteral("dd ") + ddArgs(m_plan).join(' ');
    } else {
        args << QStringLiteral("sync");
        shown = QStringLiteral("sync");
    }

    // Без `sh -c`: путь образа может содержать пробелы, а запускаем от root.
    // Массив аргументов исключает подстановку команд.
    emit logLine(QStringLiteral("$ sudo %1").arg(shown));

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_proc, &QProcess::readyReadStandardError, this, &FlashJob::onStderr);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &FlashJob::onFinished);

    m_proc->start(QStringLiteral("sudo"), args);
    if (!m_proc->waitForStarted(3000)) {
        fail(QStringLiteral("не удалось запустить sudo %1").arg(what));
        return;
    }
    // Пароль уходит в stdin sudo. dd читает образ через if=, поэтому stdin ему
    // не нужен и ничего из образа он из этой трубы не возьмёт.
    m_proc->write(normalizePassword(m_password));
    m_proc->closeWriteChannel();
}

void FlashJob::onStderr()
{
    if (!m_proc)
        return;
    m_pending += m_proc->readAllStandardError();

    // status=progress печатает строки через \r, ошибки — через \n.
    for (;;) {
        const int nl = m_pending.indexOf('\n');
        const int cr = m_pending.indexOf('\r');
        int cut = -1;
        if (nl < 0)
            cut = cr;
        else if (cr < 0)
            cut = nl;
        else
            cut = qMin(nl, cr);
        if (cut < 0)
            break;

        const QString line = QString::fromLocal8Bit(m_pending.left(cut)).trimmed();
        m_pending.remove(0, cut + 1);
        if (!line.isEmpty())
            noteStderr(line);
    }
}

void FlashJob::noteStderr(const QString &line)
{
    // Прогресс dd: "16777216 bytes (17 MB, 16 MiB) copied, 0.5 s, 33.5 MB/s"
    static const QRegularExpression reProgress(QStringLiteral("^(\\d+) bytes"));
    const auto m = reProgress.match(line);
    if (m.hasMatch()) {
        emit progress(m.captured(1).toLongLong(), qint64(m_plan.isoBytes));
        return;
    }

    if (line.contains(QLatin1String("incorrect password"), Qt::CaseInsensitive)
        || line.contains(QLatin1String("Sorry, try again"), Qt::CaseInsensitive)
        || line.contains(QStringLiteral("неверный пароль"), Qt::CaseInsensitive)
        || line.contains(QStringLiteral("попробуйте ещё раз"), Qt::CaseInsensitive)
        || line.contains(QStringLiteral("попробуйте еще раз"), Qt::CaseInsensitive)
        || line.contains(QStringLiteral("пароль не предоставлен"), Qt::CaseInsensitive)) {
        m_passwordRejected = true;
        return;
    }
    if (line.contains(QLatin1String("may have a password"), Qt::CaseInsensitive))
        return;

    emit logLine(QStringLiteral("[stderr] ") + line);
}

void FlashJob::onFinished(int exitCode, QProcess::ExitStatus status)
{
    if (!m_proc)
        return;

    onStderr();
    const QString what = m_step < m_steps.size() ? m_steps.at(m_step) : QString();
    const QString errText = QString::fromLocal8Bit(m_pending).trimmed();

    stopProcess();

    if (m_cancelled)
        return;

    if (m_passwordRejected) {
        fail(QStringLiteral("sudo отклонил пароль текущего пользователя"));
        return;
    }
    if (status != QProcess::NormalExit) {
        fail(QStringLiteral("«%1» был прерван (код %2)").arg(what).arg(exitCode));
        return;
    }
    if (exitCode != 0) {
        fail(QStringLiteral("«%1» завершился с кодом %2%3")
                 .arg(what)
                 .arg(exitCode)
                 .arg(errText.isEmpty() ? QString() : QStringLiteral(": ") + errText));
        return;
    }

    if (what == QLatin1String("dd")) {
        const double secs = double(m_clock.elapsed()) / 1000.0;
        const double mbps = secs > 0 ? double(m_plan.isoBytes) / 1048576.0 / secs : 0;
        emit progress(qint64(m_plan.isoBytes), qint64(m_plan.isoBytes));
        emit logLine(QStringLiteral("запись окончена: %1 за %2 с (%3 МБ/с)")
                         .arg(humanSize(quint64(m_plan.isoBytes)))
                         .arg(secs, 0, 'f', 1)
                         .arg(mbps, 0, 'f', 1));
    }

    ++m_step;
    nextStep();
}

void FlashJob::succeed()
{
    m_password.fill(QChar('0'));
    m_password.clear();
    emit progress(qint64(m_plan.isoBytes), qint64(m_plan.isoBytes));
    emit logLine(QStringLiteral("готово: образ записан на %1").arg(m_plan.devicePath));
    emit finished();
}

void FlashJob::fail(const QString &message)
{
    stopProcess();
    m_password.fill(QChar('0'));
    m_password.clear();
    emit failed(message);
}

void FlashJob::cancel()
{
    if (!m_proc)
        return;
    m_cancelled = true;
    emit logLine(QStringLiteral("отменено пользователем"));
    stopProcess();
    emit failed(QStringLiteral("запись отменена, флешка осталась недописанной"));
}
