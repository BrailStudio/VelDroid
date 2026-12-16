#include "app_controller.hpp"

#include "veldroid/core/hardware_probe.hpp"
#include "veldroid/core/version.hpp"
#include "veldroid/graphics/renderer_manager.hpp"

#include <QStringList>
#include <QTimer>

#include <cstdint>

namespace {

QString gb(std::uint64_t bytes) {
    if (bytes == 0) {
        return QStringLiteral("Unknown");
    }
    return QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 'f', 1) +
           QStringLiteral(" GB");
}

QString preset_label(veldroid::core::PerformancePreset preset) {
    switch (preset) {
    case veldroid::core::PerformancePreset::Low:
        return QStringLiteral("Low");
    case veldroid::core::PerformancePreset::Medium:
        return QStringLiteral("Medium");
    case veldroid::core::PerformancePreset::High:
        return QStringLiteral("High");
    case veldroid::core::PerformancePreset::Custom:
        return QStringLiteral("Custom");
    }
    return QStringLiteral("Unknown");
}

} // namespace

AppController::AppController(QObject* parent)
    : QObject(parent), started_(std::chrono::steady_clock::now()) {
    auto probe = veldroid::core::make_platform_hardware_probe();
    hardware_ = probe->probe();
    recommendation_ = veldroid::core::recommend(hardware_);

    const veldroid::graphics::RendererManager renderers;
    const auto selection = renderers.select("auto");
    rendererLabel_ = QString::fromStdString(veldroid::graphics::active_renderer_label(selection));

    accelerationLabel_ = hardware_.virtualization.whpx_available
                             ? QStringLiteral("WHPX (hardware CPU acceleration)")
                             : QStringLiteral("TCG (software emulation)");

    fps_timer_ = new QTimer(this);
    fps_timer_->setInterval(500);
    connect(fps_timer_, &QTimer::timeout, this, &AppController::refreshFps);
    fps_timer_->start();
}

QVariantMap AppController::hardware() const {
    QVariantMap map;
    map.insert(QStringLiteral("cpu"), QString::fromStdString(hardware_.cpu.model));
    map.insert(QStringLiteral("cpuVendor"), QString::fromStdString(hardware_.cpu.vendor));
    map.insert(QStringLiteral("physicalCores"), hardware_.cpu.physical_cores);
    map.insert(QStringLiteral("logicalCores"), hardware_.cpu.logical_cores);
    map.insert(QStringLiteral("ram"), gb(hardware_.memory.total_bytes));
    map.insert(QStringLiteral("ramAvailable"), gb(hardware_.memory.available_bytes));
    map.insert(QStringLiteral("gpu"), QString::fromStdString(hardware_.gpu.name));
    map.insert(QStringLiteral("gpuVendor"),
               QString::fromStdString(veldroid::core::to_string(hardware_.gpu.vendor)));
    map.insert(QStringLiteral("os"), QString::fromStdString(hardware_.os.name));
    map.insert(QStringLiteral("build"), hardware_.os.build_number);
    map.insert(QStringLiteral("freeDisk"), gb(hardware_.storage.free_bytes));
    map.insert(QStringLiteral("whpx"), hardware_.virtualization.whpx_available);
    map.insert(QStringLiteral("whpxDetail"),
               QString::fromStdString(hardware_.virtualization.detail));
    return map;
}

QVariantMap AppController::recommendation() const {
    QVariantMap map;
    map.insert(QStringLiteral("preset"), preset_label(recommendation_.preset));
    map.insert(QStringLiteral("vcpus"), recommendation_.allocation.vcpus);
    map.insert(QStringLiteral("ramMb"), recommendation_.allocation.ram_mb);
    map.insert(QStringLiteral("resolution"),
               QString::number(recommendation_.allocation.width) + QStringLiteral(" x ") +
                   QString::number(recommendation_.allocation.height));
    map.insert(QStringLiteral("dpi"), recommendation_.allocation.dpi);
    map.insert(QStringLiteral("fps"), recommendation_.allocation.fps_target);

    QStringList rationale;
    for (const auto& reason : recommendation_.rationale) {
        rationale.append(QString::fromStdString(reason));
    }
    map.insert(QStringLiteral("rationale"), rationale);
    return map;
}

QString AppController::rendererLabel() const {
    return rendererLabel_;
}

QString AppController::accelerationLabel() const {
    return accelerationLabel_;
}

QString AppController::hardwareSummary() const {
    return QString::fromStdString(veldroid::core::summary(hardware_));
}

QString AppController::version() const {
    return QString::fromUtf8(veldroid::kVersionString);
}

bool AppController::fpsMeasured() const {
    return fps_sample_.measured;
}

double AppController::fps() const {
    return fps_sample_.fps;
}

QString AppController::fpsLabel() const {
    if (!fps_sample_.measured) {
        return QStringLiteral("FPS --");
    }
    return QStringLiteral("FPS %1").arg(QString::number(fps_sample_.fps, 'f', 0));
}

const veldroid::core::HardwareInfo& AppController::hardwareInfo() const {
    return hardware_;
}

const veldroid::core::Recommendation& AppController::recommendationModel() const {
    return recommendation_;
}

void AppController::recordFrame() {
    fps_meter_.record_frame(elapsed_ms());
}

void AppController::refreshFps() {
    const QString before = fpsLabel();
    fps_sample_ = fps_meter_.sample(elapsed_ms());
    if (fpsLabel() != before) {
        emit fpsChanged();
    }
}

std::uint64_t AppController::elapsed_ms() const {
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - started_)
                             .count();
    return elapsed < 0 ? 0U : static_cast<std::uint64_t>(elapsed);
}
