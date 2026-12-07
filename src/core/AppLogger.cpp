#include "AppLogger.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QTextStream>

namespace acc {

AppLogger &AppLogger::instance() {
    static AppLogger logger;
    return logger;
}

AppLogger::AppLogger(QObject *parent) : QObject(parent) {}

QString AppLogger::logDirPath() {
    const QByteArray xdg = qgetenv("XDG_STATE_HOME");
    if (!xdg.isEmpty()) {
        return QDir(QString::fromLocal8Bit(xdg)).filePath(QStringLiteral("acer-control-center"));
    }
    return QDir::homePath() + QStringLiteral("/.local/state/acer-control-center");
}

QString AppLogger::logFilePath() {
    return QDir(logDirPath()).filePath(QStringLiteral("app.log"));
}

void AppLogger::info(const QString &component, const QString &message) {
    writeEntry(QStringLiteral("INFO"), component, message);
}

void AppLogger::warn(const QString &component, const QString &message) {
    writeEntry(QStringLiteral("WARN"), component, message);
}

void AppLogger::error(const QString &component, const QString &message) {
    writeEntry(QStringLiteral("ERROR"), component, message);
}

QStringList AppLogger::recentEntries() const {
    QMutexLocker locker(&m_mutex);
    return m_recent;
}

void AppLogger::clearRecent() {
    QMutexLocker locker(&m_mutex);
    m_recent.clear();
}

void AppLogger::writeEntry(const QString &level, const QString &component, const QString &message) {
    const QString ts = QDateTime::currentDateTime().toString(Qt::ISODate);
    const QString line = QStringLiteral("[%1] [%2] [%3] %4").arg(ts, level, component, message);

    {
        QMutexLocker locker(&m_mutex);
        m_recent.append(line);
        while (m_recent.size() > kMaxRecentLines) {
            m_recent.removeFirst();
        }

        const QString dirPath = logDirPath();
        QDir dir(dirPath);
        if (dir.exists() || dir.mkpath(QStringLiteral("."))) {
            const QString path = logFilePath();
            QFileInfo fi(path);
            if (fi.exists() && fi.size() > kMaxLogFileBytes) {
                QFile::remove(path + QStringLiteral(".1"));
                QFile::rename(path, path + QStringLiteral(".1"));
            }
            QFile file(path);
            if (file.open(QIODevice::Append | QIODevice::Text)) {
                QTextStream out(&file);
                out << line << '\n';
            }
        }
    }

    emit entryLogged(line);
}

} // namespace acc
