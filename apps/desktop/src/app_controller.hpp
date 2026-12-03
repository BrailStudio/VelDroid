#pragma once

#include "veldroid/core/hardware_info.hpp"
#include "veldroid/core/profile_advisor.hpp"

#include <QObject>
#include <QString>
#include <QVariantMap>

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

public:
    explicit AppController(QObject* parent = nullptr);

    [[nodiscard]] QVariantMap hardware() const;
    [[nodiscard]] QVariantMap recommendation() const;
    [[nodiscard]] QString rendererLabel() const;
    [[nodiscard]] QString accelerationLabel() const;
    [[nodiscard]] QString hardwareSummary() const;
    [[nodiscard]] QString version() const;

private:
    veldroid::core::HardwareInfo hardware_;
    veldroid::core::Recommendation recommendation_;
    QString rendererLabel_;
    QString accelerationLabel_;
};
