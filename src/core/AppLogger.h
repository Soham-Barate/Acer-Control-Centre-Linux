#pragma once

#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>

namespace acc {

class AppLogger : public QObject {
    Q_OBJECT
public:
    static AppLogger &instance();

    static QString logDirPath();
    static QString logFilePath();

    void info(const QString &component, const QString &message);
    void warn(const QString &component, const QString &message);
    void error(const QString &component, const QString &message);

    QStringList recentEntries() const;
    void clearRecent();

signals:
    void entryLogged(const QString &formattedLine);

private:
    explicit AppLogger(QObject *parent = nullptr);
    void writeEntry(const QString &level, const QString &component, const QString &message);

    mutable QMutex m_mutex;
    QStringList m_recent;
    static constexpr int kMaxRecentLines = 250;
    static constexpr qint64 kMaxLogFileBytes = 2 * 1024 * 1024;
};

} // namespace acc
