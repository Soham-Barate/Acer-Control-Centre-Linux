#include "core/AppConfig.h"
#include "core/HardwareCapabilities.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QStringList>
#include <cstdio>

int main(int argc, char *argv[]) {
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--diagnose") || arg == QStringLiteral("--probe")) {
            QCoreApplication cliApp(argc, argv);
            const acc::HardwareCapabilities caps = acc::HardwareCapabilities::probe();
            const bool wantJson = cliApp.arguments().contains(QStringLiteral("--json"));
            const QByteArray out = wantJson
                ? QJsonDocument(caps.toJson()).toJson(QJsonDocument::Indented)
                : (caps.toMarkdownReport().toUtf8() + '\n');
            std::fwrite(out.constData(), 1, static_cast<size_t>(out.size()), stdout);
            return 0;
        }
        if (arg == QStringLiteral("--version") || arg == QStringLiteral("-v")) {
            std::printf("acer-control-center 1.0.0\n");
            return 0;
        }
        if (arg == QStringLiteral("--help") || arg == QStringLiteral("-h")) {
            std::printf(
                "Acer Control Center (Native Linux Qt6)\n"
                "Usage: acer-control-center [OPTIONS]\n\n"
                "Options:\n"
                "  --diagnose         Print a sanitized hardware compatibility report and exit\n"
                "  --diagnose --json  Print raw hardware capability probe JSON and exit\n"
                "  --version          Print application version and exit\n"
                "  --help             Show this help message and exit\n");
            return 0;
        }
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("acer-control-center"));
    app.setApplicationDisplayName(QStringLiteral("Acer Control Center"));
    app.setOrganizationName(QStringLiteral("AcerALG"));
    app.setDesktopFileName(QStringLiteral("acer-control-center"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app-icon.svg")));

    const acc::AppSettings settings = acc::AppConfig::load();
    acc::MainWindow window;
    if (!settings.startMinimized) {
        window.show();
    }
    return app.exec();
}
