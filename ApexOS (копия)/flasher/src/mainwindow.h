#ifndef APEXOS_MAINWINDOW_H
#define APEXOS_MAINWINDOW_H

#include <QMainWindow>
#include "devices.h"
#include "flashjob.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QListWidget;
class FlashJob;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void browseImage();
    void refreshDevices();
    void onFlashClicked();
    void onJobProgress(qint64 written, qint64 total);
    void onJobLog(const QString &line);
    void onJobFailed(const QString &message);
    void onJobFinished();
    void setBusy(bool busy);

private:
    bool collectPlan(FlashJob::Plan *plan, QString *error) const;
    void appendLog(const QString &line);
    void updateStatus();

    QLineEdit *m_imageEdit = nullptr;
    QComboBox *m_deviceBox = nullptr;
    QListWidget *m_problemList = nullptr;
    QLabel *m_deviceDetails = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_flashButton = nullptr;
    QPushButton *m_refreshButton = nullptr;
    QPushButton *m_browseButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QPlainTextEdit *m_log = nullptr;

    QVector<BlockDevice> m_devices;
    FlashJob *m_job = nullptr;
    bool m_busy = false;
};

#endif // APEXOS_MAINWINDOW_H
