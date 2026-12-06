#include "mainwindow.h"
#include "flashjob.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

// Единая тема интерфейса: светлые карточки, чипы-заголовки, тёмный журнал.
const char kTheme[] = R"QSS(
QMainWindow { background: #f4f6fa; }
QWidget#centralRoot { background: #f4f6fa; }

QLabel#titleLabel { font-size: 21px; font-weight: 700; color: #16233a; }
QLabel#subtitleLabel { font-size: 12px; color: #64748b; }
QLabel#hintLabel { font-size: 11px; color: #64748b; }
QLabel#detailsLabel { font-size: 12px; color: #475569; }
QLabel#warnLabel {
    background: #fff1f2; color: #9f1239;
    border: 1px solid #fecdd3; border-radius: 10px;
    padding: 11px 14px; font-size: 12px; font-weight: 600;
}

QGroupBox {
    background: #ffffff;
    border: 1px solid #e3e8ef;
    border-radius: 12px;
    margin-top: 26px;
    padding: 16px 14px 14px 14px;
    font-size: 13px;
}
QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 14px; top: 7px;
    padding: 3px 10px;
    background: #eaf0fb;
    color: #1d4ed8;
    border: none;
    border-radius: 8px;
    font-weight: 700;
}

QLineEdit, QComboBox {
    background: #fbfcfe;
    border: 1px solid #cfd8e6;
    border-radius: 8px;
    padding: 7px 10px;
    color: #1f2937;
    selection-background-color: #2563eb;
    selection-color: #ffffff;
}
QLineEdit:focus, QComboBox:focus { border: 1px solid #2563eb; background: #ffffff; }
QLineEdit:disabled, QComboBox:disabled { background: #eef1f6; color: #9aa7b8; }
QComboBox::drop-down { border: none; width: 28px; }
QComboBox::down-arrow {
    image: none;
    width: 0; height: 0;
    border-left: 5px solid transparent;
    border-right: 5px solid transparent;
    border-top: 6px solid #64748b;
}
QComboBox QAbstractItemView {
    background: #ffffff;
    border: 1px solid #cfd8e6;
    border-radius: 8px;
    padding: 4px;
    selection-background-color: #eaf0fb;
    selection-color: #1f2937;
    outline: none;
}

QPushButton {
    background: #ffffff;
    border: 1px solid #cfd8e6;
    border-radius: 8px;
    padding: 7px 16px;
    color: #243247;
    font-weight: 600;
}
QPushButton:hover { background: #f1f5fb; border-color: #b3c0d4; }
QPushButton:pressed { background: #e4ebf6; }
QPushButton:disabled { background: #f1f4f9; border-color: #e3e8ef; color: #9aa7b8; }
QPushButton#flashButton {
    background: #b3261e;
    border: 1px solid #94190f;
    color: #ffffff;
    padding: 9px 22px;
}
QPushButton#flashButton:hover { background: #c62b22; }
QPushButton#flashButton:pressed { background: #94190f; }
QPushButton#flashButton:disabled {
    background: #e7b7b3; border-color: #e0a9a4; color: #fdf2f1;
}

QProgressBar {
    border: none;
    border-radius: 9px;
    background: #334155;
    text-align: center;
    color: #f1f5f9;
    font-size: 11px;
    font-weight: 600;
}
QProgressBar::chunk {
    border-radius: 9px;
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                                stop:0 #2563eb, stop:1 #60a5fa);
}

QListWidget#problemList {
    background: #fff7ed;
    border: 1px solid #fed7aa;
    border-radius: 8px;
    padding: 6px 8px;
    color: #9a3412;
    font-size: 12px;
}
QListWidget#problemList::item { padding: 2px 0; }

QPlainTextEdit#logEdit {
    background: #0f172a;
    color: #cbd5e1;
    border: 1px solid #1e293b;
    border-radius: 10px;
    padding: 10px;
    selection-background-color: #1d4ed8;
    selection-color: #ffffff;
}

QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: #94a3b8; border-radius: 5px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: #64748b; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal { height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: #94a3b8; border-radius: 5px; min-width: 30px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
)QSS";

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("ApexOS Flasher"));
    setMinimumWidth(760);
    setStyleSheet(QString::fromUtf8(kTheme));

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralRoot"));
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(14);

    // Заголовок.
    auto *title = new QLabel(QStringLiteral("Запись ApexOS на флешку"), central);
    title->setObjectName(QStringLiteral("titleLabel"));
    root->addWidget(title);

    auto *subtitle = new QLabel(
        QStringLiteral("Запись выполняется через sudo. Введите пароль текущего пользователя; он нигде не сохраняется."),
        central);
    subtitle->setObjectName(QStringLiteral("subtitleLabel"));
    root->addWidget(subtitle);

    // 1. Образ.
    auto *imageBox = new QGroupBox(QStringLiteral("1. Образ"), central);
    auto *imageRow = new QHBoxLayout(imageBox);
    m_imageEdit = new QLineEdit(imageBox);
    m_imageEdit->setPlaceholderText(QStringLiteral("build/apexos.efi.img или build/apexos.iso"));
    m_browseButton = new QPushButton(QStringLiteral("Обзор…"), imageBox);
    connect(m_browseButton, &QPushButton::clicked, this, &MainWindow::browseImage);
    imageRow->addWidget(m_imageEdit, 1);
    imageRow->addWidget(m_browseButton);
    root->addWidget(imageBox);

    // 2. Устройство.
    auto *devBox = new QGroupBox(QStringLiteral("2. Флешка"), central);
    auto *devLayout = new QVBoxLayout(devBox);
    auto *devRow = new QHBoxLayout;
    m_deviceBox = new QComboBox(devBox);
    m_deviceBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_refreshButton = new QPushButton(QStringLiteral("Обновить"), devBox);
    connect(m_refreshButton, &QPushButton::clicked, this, &MainWindow::refreshDevices);
    devRow->addWidget(m_deviceBox, 1);
    devRow->addWidget(m_refreshButton);
    devLayout->addLayout(devRow);

    m_deviceDetails = new QLabel(devBox);
    m_deviceDetails->setObjectName(QStringLiteral("detailsLabel"));
    m_deviceDetails->setWordWrap(true);
    devLayout->addWidget(m_deviceDetails);

    m_problemList = new QListWidget(devBox);
    m_problemList->setObjectName(QStringLiteral("problemList"));
    m_problemList->setMaximumHeight(72);
    m_problemList->hide();
    devLayout->addWidget(m_problemList);
    root->addWidget(devBox);

    // 3. Пароль и запуск.
    auto *passBox = new QGroupBox(QStringLiteral("3. Пароль пользователя"), central);
    auto *passLayout = new QVBoxLayout(passBox);
    m_passwordEdit = new QLineEdit(passBox);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    // Только ASCII: пароль уходит в sudo как есть, без раскладок и спецсимволов.
    m_passwordEdit->setMaxLength(128);
    m_passwordEdit->setPlaceholderText(QStringLiteral("пароль пользователя, под которым работаете"));
    passLayout->addWidget(m_passwordEdit);
    auto *passHint = new QLabel(
        QStringLiteral("Передаётся sudo через stdin (-S). В командную строку и в журнал не попадает."),
        passBox);
    passHint->setObjectName(QStringLiteral("hintLabel"));
    passHint->setWordWrap(true);
    passLayout->addWidget(passHint);
    root->addWidget(passBox);

    // Предупреждение.
    auto *warn = new QLabel(
        QStringLiteral("⚠  Всё содержимое выбранной флешки будет стёрто без возможности отмены."),
        central);
    warn->setObjectName(QStringLiteral("warnLabel"));
    warn->setWordWrap(true);
    root->addWidget(warn);

    // Прогресс и кнопки.
    m_progress = new QProgressBar(central);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setFixedHeight(18);
    root->addWidget(m_progress);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    m_cancelButton = new QPushButton(QStringLiteral("Отмена"), central);
    m_cancelButton->setEnabled(false);
    connect(m_cancelButton, &QPushButton::clicked, this, [this] {
        if (m_job)
            m_job->cancel();
    });
    m_flashButton = new QPushButton(QStringLiteral("Записать на флешку"), central);
    m_flashButton->setObjectName(QStringLiteral("flashButton"));
    m_flashButton->setDefault(true);
    m_flashButton->setMinimumHeight(38);
    connect(m_flashButton, &QPushButton::clicked, this, &MainWindow::onFlashClicked);
    buttons->addStretch(1);
    buttons->addWidget(m_cancelButton);
    buttons->addWidget(m_flashButton);
    root->addLayout(buttons);

    // Журнал.
    auto *logBox = new QGroupBox(QStringLiteral("Журнал"), central);
    auto *logLayout = new QVBoxLayout(logBox);
    m_log = new QPlainTextEdit(logBox);
    m_log->setObjectName(QStringLiteral("logEdit"));
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(500);
    m_log->setMinimumHeight(120);
    QFont logFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    logFont.setPointSize(logFont.pointSize() - 1);
    m_log->setFont(logFont);
    logLayout->addWidget(m_log);
    root->addWidget(logBox, 1);

    setCentralWidget(central);

    connect(m_deviceBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateStatus(); });

    refreshDevices();
    updateStatus();
}

MainWindow::~MainWindow() = default;

void MainWindow::browseImage()
{
    const QString start = QFileInfo(m_imageEdit->text()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Выберите образ"), start,
        QStringLiteral("Образы (*.img *.iso);;Все файлы (*)"));
    if (!path.isEmpty()) {
        m_imageEdit->setText(path);
        updateStatus();
    }
}

void MainWindow::refreshDevices()
{
    m_devices.clear();
    m_deviceBox->clear();
    m_problemList->clear();

    QString error;
    m_devices = scanBlockDevices(&error);
    if (!error.isEmpty()) {
        m_problemList->addItem(QStringLiteral("lsblk: ") + error);
        m_problemList->show();
    }

    for (int i = 0; i < m_devices.size(); ++i) {
        const BlockDevice &d = m_devices.at(i);
        if (d.holdsSystem) {
            m_problemList->addItem(
                QStringLiteral("%1 (%2, %3) — на нём система, не показываю")
                    .arg(d.path, humanSize(d.bytes), d.model));
            continue;
        }
        const QString label = QStringLiteral("%1 — %2%3")
                                  .arg(d.path, humanSize(d.bytes),
                                       d.model.isEmpty() ? QString() : QStringLiteral(" — ") + d.model);
        m_deviceBox->addItem(label, i);
    }

    if (m_deviceBox->count() == 0) {
        m_deviceBox->addItem(QStringLiteral("съёмных дисков не найдено"), -1);
    }
    if (m_problemList->count() > 0)
        m_problemList->show();

    updateStatus();
}

void MainWindow::updateStatus()
{
    const int idx = m_deviceBox->currentData().toInt();
    if (idx >= 0 && idx < m_devices.size()) {
        const BlockDevice &d = m_devices.at(idx);
        QString text = QStringLiteral("%1 · %2 · интерфейс: %3")
                           .arg(d.path, humanSize(d.bytes),
                                d.transport.isEmpty() ? QStringLiteral("?") : d.transport);
        if (!d.mounts.isEmpty())
            text += QStringLiteral(" · смонтирован: ") + d.mounts.join(QStringLiteral(", "));
        m_deviceDetails->setText(text);
    } else {
        m_deviceDetails->setText(QStringLiteral("Вставьте USB-флешку и нажмите «Обновить»."));
    }

    const bool haveImage = QFileInfo(m_imageEdit->text()).isFile();
    m_flashButton->setEnabled(!m_busy && haveImage && idx >= 0);
}

bool MainWindow::collectPlan(FlashJob::Plan *plan, QString *error) const
{
    const QString image = m_imageEdit->text().trimmed();
    const QFileInfo fi(image);
    if (!fi.isFile()) {
        *error = QStringLiteral("образ не найден: %1").arg(image);
        return false;
    }

    const int idx = m_deviceBox->currentData().toInt();
    if (idx < 0 || idx >= m_devices.size()) {
        *error = QStringLiteral("не выбрана флешка");
        return false;
    }
    const BlockDevice &d = m_devices.at(idx);
    if (d.holdsSystem) {
        *error = QStringLiteral("на %1 находится система").arg(d.path);
        return false;
    }
    if (fi.size() > qint64(d.bytes)) {
        *error = QStringLiteral("образ %1 больше флешки %2")
                     .arg(humanSize(quint64(fi.size())), humanSize(d.bytes));
        return false;
    }

    plan->isoPath = fi.absoluteFilePath();
    plan->devicePath = d.path;
    plan->isoBytes = quint64(fi.size());
    plan->deviceBytes = d.bytes;
    plan->toUmount = mountedPartitions(d);
    return true;
}

void MainWindow::onFlashClicked()
{
    if (m_busy)
        return;

    FlashJob::Plan plan;
    QString error;
    if (!collectPlan(&plan, &error)) {
        QMessageBox::warning(this, QStringLiteral("Нельзя записать"), error);
        return;
    }

    const QString password = m_passwordEdit->text();
    if (password.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Нужен пароль"),
                             QStringLiteral("Введите пароль пользователя, под которым работаете (sudo его и проверяет)."));
        return;
    }

    // Подтверждение: обычный диалог ОК/Отмена без ввода имени устройства.
    const auto answer = QMessageBox::warning(
        this, QStringLiteral("Подтверждение"),
        QStringLiteral("Всё содержимое %1 (%2) будет стёрто.")
            .arg(plan.devicePath, humanSize(plan.deviceBytes)),
        QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Ok) {
        appendLog(QStringLiteral("запись отменена пользователем"));
        return;
    }

    // Проверяем пароль отдельным дешёвым вызовом, чтобы не портить диск зря.
    setBusy(true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool pwdOk = FlashJob::verifyPassword(password, &error);
    QApplication::restoreOverrideCursor();
    if (!pwdOk) {
        setBusy(false);
        m_passwordEdit->clear();
        QMessageBox::critical(
            this, QStringLiteral("Проверка sudo не прошла"),
            QStringLiteral("Введите пароль текущей учётной записи (не root) и проверьте, что ей разрешён sudo.\n\n%1")
                .arg(error));
        return;
    }

    appendLog(QStringLiteral("образ: %1 (%2)").arg(plan.isoPath, humanSize(plan.isoBytes)));
    appendLog(QStringLiteral("устройство: %1 (%2)").arg(plan.devicePath, humanSize(plan.deviceBytes)));
    if (!plan.toUmount.isEmpty())
        appendLog(QStringLiteral("размонтирую: ") + plan.toUmount.join(QStringLiteral(", ")));

    m_job = new FlashJob(this);
    connect(m_job, &FlashJob::progress, this, &MainWindow::onJobProgress);
    connect(m_job, &FlashJob::logLine, this, &MainWindow::onJobLog);
    connect(m_job, &FlashJob::failed, this, &MainWindow::onJobFailed);
    connect(m_job, &FlashJob::finished, this, &MainWindow::onJobFinished);
    m_job->start(plan, password);

    m_passwordEdit->clear();
    setBusy(true);
}

void MainWindow::onJobProgress(qint64 written, qint64 total)
{
    if (total <= 0)
        return;
    m_progress->setValue(int(written * 100 / total));
}

void MainWindow::onJobLog(const QString &line)
{
    appendLog(line);
}

void MainWindow::onJobFailed(const QString &message)
{
    appendLog(QStringLiteral("ОШИБКА: ") + message);
    setBusy(false);
    QMessageBox::critical(this, QStringLiteral("Запись не удалась"), message);
}

void MainWindow::onJobFinished()
{
    m_progress->setValue(100);
    setBusy(false);
    QMessageBox::information(
        this, QStringLiteral("Готово"),
        QStringLiteral("Образ записан. Можно вынимать флешку.\n\n"
                       "В UEFI: Secure Boot — Disabled, флешку выбирайте в Boot Menu (F11 на ASRock)."));
}

void MainWindow::setBusy(bool busy)
{
    m_busy = busy;
    m_flashButton->setEnabled(!busy);
    m_cancelButton->setEnabled(busy);
    m_refreshButton->setEnabled(!busy);
    m_browseButton->setEnabled(!busy);
    m_deviceBox->setEnabled(!busy);
    m_imageEdit->setEnabled(!busy);
    m_passwordEdit->setEnabled(!busy);
    if (!busy)
        updateStatus();
}

void MainWindow::appendLog(const QString &line)
{
    m_log->appendPlainText(line);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_busy) {
        const auto answer = QMessageBox::question(
            this, QStringLiteral("Идёт запись"),
            QStringLiteral("Запись ещё идёт. Прервать и выйти? Флешка останется в неполном состоянии."));
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        if (m_job)
            m_job->cancel();
    }
    event->accept();
}
