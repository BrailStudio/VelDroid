#pragma once

#include "veldroid/gaming/game_library.hpp"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

/// Host-side "My Games" bridge. It owns the single `GameLibraryStore` for the
/// desktop process and turns library records into plain values for QML.
///
/// Adding an APK writes inspection metadata only. Nothing here installs a
/// package or talks to Android, and every record stays `Unverified` until a
/// test on listed hardware says otherwise. Inspection runs synchronously on the
/// UI thread, so a very large APK briefly blocks the window; that is a known
/// limit of this increment, not a claim that adding is fast.
class LibraryController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList games READ games NOTIFY gamesChanged)
    Q_PROPERTY(QStringList problems READ problems NOTIFY problemsChanged)
    Q_PROPERTY(QString libraryPath READ libraryPath CONSTANT)
    Q_PROPERTY(bool available READ available NOTIFY availabilityChanged)
    Q_PROPERTY(QString unavailableReason READ unavailableReason NOTIFY availabilityChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit LibraryController(QObject* parent = nullptr);

    [[nodiscard]] QVariantList games() const;
    [[nodiscard]] QStringList problems() const;
    [[nodiscard]] QString libraryPath() const;
    [[nodiscard]] bool available() const;
    [[nodiscard]] QString unavailableReason() const;
    [[nodiscard]] QString status() const;

    /// Re-reads every record. Called once when the controller is created and
    /// after every successful change.
    Q_INVOKABLE void refresh();

    /// Inspects one local APK and saves its metadata. The returned map holds
    /// `ok`, `error`, `warnings` (a list) and, on success, `name` and
    /// `packageId`. It does not install anything.
    Q_INVOKABLE QVariantMap addApk(const QUrl& file);

    /// Deletes the library record, not the APK and not an installed package.
    Q_INVOKABLE bool removeGame(const QString& packageId);

signals:
    void gamesChanged();
    void problemsChanged();
    void availabilityChanged();
    void statusChanged();

private:
    void setStatus(const QString& text);

    std::unique_ptr<veldroid::gaming::GameLibraryStore> store_;
    QString library_path_;
    QString unavailable_reason_;
    QVariantList games_;
    QStringList problems_;
    QString status_;
};
