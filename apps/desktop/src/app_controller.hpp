#pragma once

#include "veldroid/core/hardware_info.hpp"
#include "veldroid/core/profile_advisor.hpp"
#include "veldroid/graphics/fps_meter.hpp"

#include <QObject>
#include <QString>
#include <QVariantMap>

#include <chrono>

class QTimer;

/// Thin presentation layer over the core libraries. It owns no emulator state
/// yet; it probes the host once and exposes measured values to QML. Every value
/// that could not be measured is labelled as unknown rather than guessed.
class AppController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantMap hardware READ hardware CONSTANT)
    Q_PROPERTY(QVariantMap recommendation READ recommendation CONSTANT)
    Q_PROPERTY(QString rendererLabel READ rendererLabel CONSTANT)
    Q_PROPERTY(QString accelerationLabel READ accelerationLabel CONSTANT)
    Q_PROPERTY(QString hardwareSummary READ hardwareSummary CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(bool fpsMeasured READ fpsMeasured NOTIFY fpsChanged)
    Q_PROPERTY(double fps READ fps NOTIFY fpsChanged)
    Q_PROPERTY(QString fpsLabel READ fpsLabel NOTIFY fpsChanged)

public:
    explicit AppController(QObject* parent = nullptr);

    [[nodiscard]] QVariantMap hardware() const;
    [[nodiscard]] QVariantMap recommendation() const;
    [[nodiscard]] QString rendererLabel() const;
    [[nodiscard]] QString accelerationLabel() const;
    [[nodiscard]] QString hardwareSummary() const;
    [[nodiscard]] QString version() const;

    [[nodiscard]] bool fpsMeasured() const;
    [[nodiscard]] double fps() const;
    [[nodiscard]] QString fpsLabel() const;

    /// The probed host and the advisor result, shared with the other
    /// controllers so the shell probes the machine once.
    [[nodiscard]] const veldroid::core::HardwareInfo& hardwareInfo() const;
    [[nodiscard]] const veldroid::core::Recommendation& recommendationModel() const;

    /// Call once for every frame the emulator actually presented. Nothing calls
    /// this until the graphics bridge exists, so the overlay stays "FPS --".
    Q_INVOKABLE void recordFrame();

signals:
    void fpsChanged();

private:
    void refreshFps();
    [[nodiscard]] std::uint64_t elapsed_ms() const;

    veldroid::core::HardwareInfo hardware_;
    veldroid::core::Recommendation recommendation_;
    QString rendererLabel_;
    QString accelerationLabel_;

    veldroid::graphics::FpsMeter fps_meter_;
    veldroid::graphics::FpsSample fps_sample_;
    std::chrono::steady_clock::time_point started_;
    QTimer* fps_timer_ = nullptr;
};
