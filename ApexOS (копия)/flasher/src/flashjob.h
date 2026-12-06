#ifndef APEXOS_FLASHJOB_H
#define APEXOS_FLASHJOB_H

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QStringList>

// Запись образа на устройство через `sudo -S dd`.
// Пароль текущего пользователя берём в GUI и передаём sudo через stdin (-S):
// в argv и в файлы он не попадает. stdin самого dd закрыт (/dev/null), иначе
// sudo -S читал бы оттуда данные образа.
class FlashJob : public QObject {
    Q_OBJECT
public:
    struct Plan {
        QString isoPath;
        QString devicePath;
        quint64 isoBytes = 0;
        quint64 deviceBytes = 0;
        QStringList toUmount;
        int blockSize = 4 * 1024 * 1024;
    };

    explicit FlashJob(QObject *parent = nullptr);
    ~FlashJob() override;

    void start(const Plan &plan, const QString &password);
    bool isRunning() const;
    QString devicePath() const { return m_plan.devicePath; }

    // Проверка пароля без записи на диск: `sudo -S -k -v`.
    static bool verifyPassword(const QString &password, QString *error);

    // Точный пароль + завершающий '\n' для sudo -S; пробелы сохраняются.
    static QByteArray normalizePassword(const QString &password);

    // Аргументы dd для плана (вынесено, чтобы selftest проверял их без запуска).
    static QStringList ddArgs(const Plan &plan);

signals:
    void progress(qint64 written, qint64 total);
    void logLine(const QString &line);
    void failed(const QString &message);
    void finished();

public slots:
    void cancel();

private slots:
    void onStderr();
    void onFinished(int exitCode, QProcess::ExitStatus status);

private:
    void nextStep();
    void noteStderr(const QString &line);
    void succeed();
    void fail(const QString &message);
    void stopProcess();

    Plan m_plan;
    QString m_password;
    QProcess *m_proc = nullptr;
    QElapsedTimer m_clock;
    QStringList m_steps;
    int m_step = 0;
    bool m_passwordRejected = false;
    bool m_cancelled = false;
    QByteArray m_pending;
};

#endif // APEXOS_FLASHJOB_H
