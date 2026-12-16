#include "instance_controller.hpp"

#include <QDir>
#include <QStandardPaths>

#include <filesystem>
#include <string>

namespace {

constexpr const char* kInstanceId = "main";

std::filesystem::path to_filesystem_path(const QString& local_path) {
#if defined(_WIN32)
    return std::filesystem::path(local_path.toStdWString());
#else
    return std::filesystem::path(local_path.toStdString());
#endif
}

QString preset_label(veldroid::core::PerformancePreset preset) {
    using veldroid::core::PerformancePreset;
    switch (preset) {
    case PerformancePreset::Low:
        return QStringLiteral("Low");
    case PerformancePreset::Medium:
        return QStringLiteral("Medium");
    case PerformancePreset::High:
        return QStringLiteral("High");
    case PerformancePreset::Custom:
        return QStringLiteral("Custom");
    }
    return QStringLiteral("Unknown");
}

veldroid::core::ResourceAllocation allocation_of(const veldroid::core::InstanceConfig& config) {
    return {config.cpu_cores, config.ram_mb, config.width, config.height, config.dpi,
            config.fps_target};
}

} // namespace

InstanceController::InstanceController(const veldroid::core::HardwareInfo& hardware,
                                       const veldroid::core::Recommendation& recommendation,
                                       QObject* parent)
    : QObject(parent), hardware_(hardware), recommendation_(recommendation) {
    seed_from_recommendation();

    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QDir root(base.isEmpty() ? QDir::homePath() : base);
    const QString directory = root.filePath(QStringLiteral("instances"));
    config_path_ = QDir(directory).filePath(QString::fromLatin1(kInstanceId) +
                                            QStringLiteral(".json"));

    std::string error;
    store_ = veldroid::core::InstanceConfigStore::open(to_filesystem_path(directory), error);
    if (!store_) {
        load_state_ = QStringLiteral("unavailable");
        writable_ = false;
        blocked_reason_ = QStringLiteral("the configuration store could not be opened: ") +
                          QString::fromStdString(error);
        status_ = QStringLiteral("Cannot save: ") + blocked_reason_;
        refresh_warnings();
        return;
    }

    const auto loaded = store_->load(kInstanceId);
    switch (loaded.status) {
    case veldroid::core::ConfigLoadStatus::Loaded:
        config_ = *loaded.config;
        config_.id = kInstanceId;
        load_state_ = QStringLiteral("loaded");
        status_ = QStringLiteral("Loaded the saved configuration.");
        break;
    case veldroid::core::ConfigLoadStatus::NotFound:
        load_state_ = QStringLiteral("new");
        dirty_ = true;
        status_ = QStringLiteral("No saved configuration yet. Save to create ") + config_path_;
        break;
    case veldroid::core::ConfigLoadStatus::Invalid:
        load_state_ = QStringLiteral("invalid");
        writable_ = false;
        blocked_reason_ = QStringLiteral("the saved configuration is invalid and was left untouched: ") +
                          QString::fromStdString(loaded.error);
        status_ = QStringLiteral("Saving is disabled because ") + blocked_reason_;
        break;
    case veldroid::core::ConfigLoadStatus::NewerSchema:
        load_state_ = QStringLiteral("newer");
        writable_ = false;
        blocked_reason_ =
            QStringLiteral("the saved configuration was written by a newer VelDroid and was left untouched");
        status_ = QStringLiteral("Saving is disabled because ") + blocked_reason_ + QStringLiteral(".");
        break;
    }

    refresh_warnings();
}

QString InstanceController::instanceId() const {
    return QString::fromLatin1(kInstanceId);
}

QString InstanceController::configPath() const {
    return config_path_;
}

QString InstanceController::loadState() const {
    return load_state_;
}

bool InstanceController::writable() const {
    return writable_;
}

bool InstanceController::dirty() const {
    return dirty_;
}

QString InstanceController::status() const {
    return status_;
}

QStringList InstanceController::warnings() const {
    return warnings_;
}

QString InstanceController::preset() const {
    return QString::fromStdString(std::string(veldroid::core::to_string(config_.preset)));
}

QString InstanceController::presetLabel() const {
    return preset_label(config_.preset);
}

int InstanceController::vcpus() const {
    return config_.cpu_cores;
}

void InstanceController::setVcpus(int value) {
    const int clamped = value < 1 ? 1 : value;
    if (config_.cpu_cores == clamped) {
        return;
    }
    config_.cpu_cores = clamped;
    emit vcpusChanged();
    mark_edited(true);
}

int InstanceController::ramMb() const {
    return config_.ram_mb;
}

void InstanceController::setRamMb(int value) {
    const int clamped = value < 512 ? 512 : value;
    if (config_.ram_mb == clamped) {
        return;
    }
    config_.ram_mb = clamped;
    emit ramMbChanged();
    mark_edited(true);
}

int InstanceController::fpsTarget() const {
    return config_.fps_target;
}

void InstanceController::setFpsTarget(int value) {
    if (config_.fps_target == value) {
        return;
    }
    config_.fps_target = value;
    emit fpsTargetChanged();
    mark_edited(true);
}

bool InstanceController::audioEnabled() const {
    return config_.audio_enabled;
}

void InstanceController::setAudioEnabled(bool value) {
    if (config_.audio_enabled == value) {
        return;
    }
    config_.audio_enabled = value;
    emit audioEnabledChanged();
    mark_edited(false);
}

int InstanceController::ramLimitMb() const {
    return veldroid::core::safe_ram_limit_mb(hardware_);
}

int InstanceController::vcpuLimit() const {
    return veldroid::core::safe_vcpu_limit(hardware_);
}

void InstanceController::save() {
    if (!store_ || !writable_) {
        set_status(QStringLiteral("Cannot save: ") + blocked_reason_ + QStringLiteral("."));
        return;
    }

    const auto report = veldroid::core::validate(config_);
    QString first_error;
    for (const auto& issue : report.issues()) {
        if (issue.severity == veldroid::core::Severity::Error && first_error.isEmpty()) {
            first_error = QString::fromStdString(issue.message);
        }
    }
    if (!report.ok()) {
        set_status(QStringLiteral("Not saved: ") + first_error);
        return;
    }

    std::string error;
    if (!store_->save(config_, error)) {
        set_status(QStringLiteral("Not saved: ") + QString::fromStdString(error));
        return;
    }

    set_dirty(false);
    set_status(QStringLiteral("Saved to ") + config_path_);
    refresh_warnings();
}

void InstanceController::applyRecommendation() {
    const bool changed = apply_allocation(recommendation_.preset, recommendation_.allocation);
    set_status(changed ? QStringLiteral("Applied the recommended profile. Save to keep it.")
                       : QStringLiteral("The recommended profile is already applied."));
}

void InstanceController::applyPreset(const QString& preset) {
    const auto parsed = veldroid::core::performance_preset_from_string(preset.toStdString());
    if (!parsed || *parsed == veldroid::core::PerformancePreset::Custom) {
        set_status(QStringLiteral("Unknown preset: ") + preset);
        return;
    }

    const auto allocation = veldroid::core::allocation_for_preset(*parsed, hardware_);
    if (!allocation) {
        set_status(QStringLiteral("That preset has no fixed allocation."));
        return;
    }

    const bool changed = apply_allocation(*parsed, *allocation);
    set_status(changed ? QStringLiteral("Applied the ") + preset_label(*parsed) +
                             QStringLiteral(" profile. Save to keep it.")
                       : QStringLiteral("The ") + preset_label(*parsed) +
                             QStringLiteral(" profile is already applied."));
}

bool InstanceController::apply_allocation(
    veldroid::core::PerformancePreset preset,
    const veldroid::core::ResourceAllocation& allocation) {
    const bool changed =
        config_.preset != preset || config_.cpu_cores != allocation.vcpus ||
        config_.ram_mb != allocation.ram_mb || config_.width != allocation.width ||
        config_.height != allocation.height || config_.dpi != allocation.dpi ||
        config_.fps_target != allocation.fps_target;

    config_.preset = preset;
    config_.cpu_cores = allocation.vcpus;
    config_.ram_mb = allocation.ram_mb;
    config_.width = allocation.width;
    config_.height = allocation.height;
    config_.dpi = allocation.dpi;
    config_.fps_target = allocation.fps_target;

    if (!changed) {
        return false;
    }

    emit presetChanged();
    emit vcpusChanged();
    emit ramMbChanged();
    emit fpsTargetChanged();
    set_dirty(true);
    refresh_warnings();
    return true;
}

void InstanceController::seed_from_recommendation() {
    config_.id = kInstanceId;
    config_.display_name = "VelDroid";
    config_.preset = recommendation_.preset;
    config_.cpu_cores = recommendation_.allocation.vcpus;
    config_.ram_mb = recommendation_.allocation.ram_mb;
    config_.width = recommendation_.allocation.width;
    config_.height = recommendation_.allocation.height;
    config_.dpi = recommendation_.allocation.dpi;
    config_.fps_target = recommendation_.allocation.fps_target;
}

void InstanceController::mark_edited(bool performance_change) {
    if (performance_change && config_.preset != veldroid::core::PerformancePreset::Custom) {
        config_.preset = veldroid::core::PerformancePreset::Custom;
        emit presetChanged();
    }
    set_dirty(true);
    refresh_warnings();
}

void InstanceController::refresh_warnings() {
    QStringList findings;

    for (const auto& issue : veldroid::core::validate(config_).issues()) {
        if (issue.severity == veldroid::core::Severity::Warning) {
            findings.append(QString::fromStdString(issue.message));
        }
    }
    for (const auto& issue :
         veldroid::core::validate_allocation(hardware_, allocation_of(config_)).issues()) {
        if (issue.severity == veldroid::core::Severity::Warning) {
            findings.append(QString::fromStdString(issue.message));
        }
    }

    if (warnings_ == findings) {
        return;
    }
    warnings_ = findings;
    emit warningsChanged();
}

void InstanceController::set_status(const QString& text) {
    if (status_ == text) {
        return;
    }
    status_ = text;
    emit statusChanged();
}

void InstanceController::set_dirty(bool value) {
    if (dirty_ == value) {
        return;
    }
    dirty_ = value;
    emit dirtyChanged();
}
