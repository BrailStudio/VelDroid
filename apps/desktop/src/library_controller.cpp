#include "library_controller.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <filesystem>
#include <string>
#include <utility>

namespace {

QString compatibility_label(veldroid::gaming::CompatibilityStatus status) {
    using veldroid::gaming::CompatibilityStatus;
    switch (status) {
    case CompatibilityStatus::Tested:
        return QStringLiteral("Tested");
    case CompatibilityStatus::PartiallyTested:
        return QStringLiteral("Partially tested");
    case CompatibilityStatus::Incompatible:
        return QStringLiteral("Incompatible");
    case CompatibilityStatus::Unverified:
        return QStringLiteral("Unverified");
    }
    return QStringLiteral("Unverified");
}

/// The label the store recorded, or the package id when the manifest carried no
/// usable label. The UI never invents a display name.
QString display_name_of(const veldroid::gaming::GameLibraryEntry& entry) {
    if (!entry.display_name.empty()) {
        return QString::fromStdString(entry.display_name);
    }
    return QString::fromStdString(entry.package_id);
}

/// UTF-16 on Windows so a non-ASCII user name survives the conversion; UTF-8
/// elsewhere.
std::filesystem::path to_filesystem_path(const QString& local_path) {
#if defined(_WIN32)
    return std::filesystem::path(local_path.toStdWString());
#else
    return std::filesystem::path(local_path.toStdString());
#endif
}

QString iso_now_utc() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

} // namespace

LibraryController::LibraryController(QObject* parent) : QObject(parent) {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QDir root(base.isEmpty() ? QDir::homePath() : base);
    library_path_ = root.filePath(QStringLiteral("GameProfiles"));

    std::string error;
    store_ = veldroid::gaming::GameLibraryStore::open(to_filesystem_path(library_path_), error);
    if (!store_) {
        unavailable_reason_ = QString::fromStdString(error);
    }

    refresh();
    emit availabilityChanged();
}

QVariantList LibraryController::games() const {
    return games_;
}

QStringList LibraryController::problems() const {
    return problems_;
}

QString LibraryController::libraryPath() const {
    return library_path_;
}

bool LibraryController::available() const {
    return store_ != nullptr;
}

QString LibraryController::unavailableReason() const {
    return unavailable_reason_;
}

QString LibraryController::status() const {
    return status_;
}

void LibraryController::refresh() {
    games_.clear();
    problems_.clear();

    if (store_) {
        veldroid::gaming::LibraryListing listing;
        std::string error;
        if (!store_->list(listing, error)) {
            unavailable_reason_ = QString::fromStdString(error);
            emit availabilityChanged();
        } else {
            for (const auto& entry : listing.entries) {
                QVariantMap row;
                row.insert(QStringLiteral("packageId"),
                           QString::fromStdString(entry.package_id));
                row.insert(QStringLiteral("name"), display_name_of(entry));
                row.insert(QStringLiteral("versionName"),
                           QString::fromStdString(entry.version_name));
                row.insert(QStringLiteral("abi"), QString::fromStdString(entry.abi));
                row.insert(QStringLiteral("hasNativeCode"), entry.has_native_code);
                row.insert(QStringLiteral("compatibility"),
                           QString::fromStdString(
                               veldroid::gaming::to_string(entry.compatibility)));
                row.insert(QStringLiteral("compatibilityLabel"),
                           compatibility_label(entry.compatibility));
                row.insert(QStringLiteral("addedAt"),
                           QString::fromStdString(entry.added_at_utc));
                row.insert(QStringLiteral("sourceApk"),
                           QString::fromStdString(entry.source_apk));

                QStringList issues;
                for (const auto& issue : entry.known_issues) {
                    issues.append(QString::fromStdString(issue));
                }
                row.insert(QStringLiteral("knownIssues"), issues);
                games_.append(row);
            }

            for (const auto& problem : listing.problems) {
                problems_.append(QString::fromStdString(problem));
            }
        }
    }

    emit gamesChanged();
    emit problemsChanged();
}

QVariantMap LibraryController::addApk(const QUrl& file) {
    QVariantMap result;
    result.insert(QStringLiteral("ok"), false);

    if (!store_) {
        result.insert(QStringLiteral("error"),
                      QStringLiteral("The game library is unavailable: ") + unavailable_reason_);
        result.insert(QStringLiteral("warnings"), QStringList{});
        return result;
    }

    if (!file.isLocalFile()) {
        result.insert(QStringLiteral("error"),
                      QStringLiteral("Choose a local .apk file."));
        result.insert(QStringLiteral("warnings"), QStringList{});
        return result;
    }

    const QString local_path = file.toLocalFile();
    if (!QFileInfo(local_path).isFile()) {
        result.insert(QStringLiteral("error"),
                      QStringLiteral("That path is not a file."));
        result.insert(QStringLiteral("warnings"), QStringList{});
        return result;
    }

    const auto added = veldroid::gaming::add_apk_to_library(
        *store_, to_filesystem_path(local_path), iso_now_utc().toStdString());

    QStringList warnings;
    for (const auto& warning : added.warnings) {
        warnings.append(QString::fromStdString(warning));
    }
    result.insert(QStringLiteral("warnings"), warnings);

    if (!added.ok || !added.entry.has_value()) {
        const QString error = added.ok
                                  ? QStringLiteral("The APK was inspected but no record was written.")
                                  : QString::fromStdString(added.error);
        result.insert(QStringLiteral("error"), error);
        setStatus(QStringLiteral("Could not add the APK: ") + error);
        return result;
    }

    const auto& entry = *added.entry;
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("packageId"), QString::fromStdString(entry.package_id));
    result.insert(QStringLiteral("name"), display_name_of(entry));
    result.insert(QStringLiteral("error"), QString());

    refresh();
    setStatus(QStringLiteral("Added %1 (%2) to the library. Nothing was installed.")
                  .arg(display_name_of(entry), QString::fromStdString(entry.package_id)));
    return result;
}

bool LibraryController::removeGame(const QString& packageId) {
    if (!store_) {
        setStatus(QStringLiteral("The game library is unavailable: ") + unavailable_reason_);
        return false;
    }

    std::string error;
    if (!store_->remove(packageId.toStdString(), error)) {
        setStatus(QStringLiteral("Could not remove the record: ") +
                  QString::fromStdString(error));
        return false;
    }

    refresh();
    setStatus(QStringLiteral("Removed the library record for %1. The APK was not deleted.")
                  .arg(packageId));
    return true;
}

void LibraryController::setStatus(const QString& text) {
    if (status_ == text) {
        return;
    }
    status_ = text;
    emit statusChanged();
}
