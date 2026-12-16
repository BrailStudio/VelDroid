#pragma once

#include <QDir>
#include <QStandardPaths>
#include <QString>

#include <filesystem>

namespace veldroid::desktop {

/// Local path as a `std::filesystem::path`. UTF-16 on Windows so a non-ASCII
/// user name survives the conversion; UTF-8 elsewhere.
inline std::filesystem::path to_filesystem_path(const QString& local_path) {
#if defined(_WIN32)
    return std::filesystem::path(local_path.toStdWString());
#else
    return std::filesystem::path(local_path.toStdString());
#endif
}

/// The per-user VelDroid data directory, or the home directory when the platform
/// does not provide one.
inline QString app_data_root() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return base.isEmpty() ? QDir::homePath() : base;
}

} // namespace veldroid::desktop
