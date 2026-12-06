// Точка входа ApexOS Flasher.
// Обычный запуск: GUI.  `--selftest` проверяет логику без записи на устройства.
#include "mainwindow.h"

#include <QApplication>

int runSelftest();

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    // Fusion — нейтральная база, чтобы тема QSS выглядела одинаково в любом DE.
    app.setStyle(QStringLiteral("Fusion"));
    app.setApplicationName(QStringLiteral("apexos-flasher"));
    app.setApplicationDisplayName(QStringLiteral("ApexOS Flasher"));

    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--selftest") == 0)
            return runSelftest();
    }

    MainWindow window;
    window.show();
    return app.exec();
}
