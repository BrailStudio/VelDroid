#pragma once

#include "veldroid/core/config_store.hpp"
#include "veldroid/core/hardware_info.hpp"
#include "veldroid/core/instance_config.hpp"
#include "veldroid/core/profile_advisor.hpp"

#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>

/// Host-side bridge for the persisted instance configuration.
///
/// Until the service process exists, the desktop process is the only writer and
/// hosts this store in-process. ADR 0009 requires a single writer; it does not
/// require a separate process. When the IPC service arrives this class becomes
/// its client and the store moves behind that boundary.
///
/// Edits are kept in memory and only `save()` writes. A configuration written
/// by a newer build, or one that cannot be parsed, is left untouched and saving
/// is disabled, so a bad file is never silently replaced.
class InstanceController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString instanceId READ instanceId CONSTANT)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)
    Q_PROPERTY(QString loadState READ loadState NOTIFY stateChanged)
    Q_PROPERTY(bool writable READ writable NOTIFY stateChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY warningsChanged)
    Q_PROPERTY(QString preset READ preset NOTIFY presetChanged)
    Q_PROPERTY(QString presetLabel READ presetLabel NOTIFY presetChanged)
    Q_PROPERTY(int vcpus READ vcpus WRITE setVcpus NOTIFY vcpusChanged)
    Q_PROPERTY(int ramMb READ ramMb WRITE setRamMb NOTIFY ramMbChanged)
    Q_PROPERTY(int fpsTarget READ fpsTarget WRITE setFpsTarget NOTIFY fpsTargetChanged)
    Q_PROPERTY(bool audioEnabled READ audioEnabled WRITE setAudioEnabled NOTIFY audioEnabledChanged)
    Q_PROPERTY(int ramLimitMb READ ramLimitMb CONSTANT)
    Q_PROPERTY(int vcpuLimit READ vcpuLimit CONSTANT)

public:
    InstanceController(const veldroid::core::HardwareInfo& hardware,
                       const veldroid::core::Recommendation& recommendation,
                       QObject* parent = nullptr);

    [[nodiscard]] QString instanceId() const;
    [[nodiscard]] QString configPath() const;
    [[nodiscard]] QString loadState() const;
    [[nodiscard]] bool writable() const;
    [[nodiscard]] bool dirty() const;
    [[nodiscard]] QString status() const;
    [[nodiscard]] QStringList warnings() const;
    [[nodiscard]] QString preset() const;
    [[nodiscard]] QString presetLabel() const;

    [[nodiscard]] int vcpus() const;
    void setVcpus(int value);

    [[nodiscard]] int ramMb() const;
    void setRamMb(int value);

    [[nodiscard]] int fpsTarget() const;
    void setFpsTarget(int value);

    [[nodiscard]] bool audioEnabled() const;
    void setAudioEnabled(bool value);

    [[nodiscard]] int ramLimitMb() const;
    [[nodiscard]] int vcpuLimit() const;

    /// Validates and writes the in-memory configuration atomically. Errors block
    /// the save; warnings are kept in `warnings`.
    Q_INVOKABLE void save();

    /// Resets the performance fields to the advisor's starting point. It does
    /// not save: the change is left dirty so the user can review it.
    Q_INVOKABLE void applyRecommendation();

    /// Applies a fixed preset ("low", "medium" or "high") for this host. Custom
    /// is not a fixed preset and is refused. Does not save.
    Q_INVOKABLE void applyPreset(const QString& preset);

signals:
    void stateChanged();
    void dirtyChanged();
    void statusChanged();
    void warningsChanged();
    void presetChanged();
    void vcpusChanged();
    void ramMbChanged();
    void fpsTargetChanged();
    void audioEnabledChanged();

private:
    void seed_from_recommendation();
    bool apply_allocation(veldroid::core::PerformancePreset preset,
                          const veldroid::core::ResourceAllocation& allocation);
    void mark_edited(bool performance_change);
    void refresh_warnings();
    void set_status(const QString& text);
    void set_dirty(bool value);

    veldroid::core::HardwareInfo hardware_;
    veldroid::core::Recommendation recommendation_;
    std::unique_ptr<veldroid::core::InstanceConfigStore> store_;
    veldroid::core::InstanceConfig config_;
    QString config_path_;
    QString load_state_;
    QString blocked_reason_;
    QString status_;
    QStringList warnings_;
    bool writable_ = true;
    bool dirty_ = false;
};
