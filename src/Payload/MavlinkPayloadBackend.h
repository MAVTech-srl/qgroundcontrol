#pragma once

#include <QtCore/QPointer>

#include "PayloadBackend.h"

class Gimbal;
class MavlinkCameraControlInterface;
class Vehicle;

class MavlinkPayloadBackend : public PayloadBackend
{
public:
    explicit MavlinkPayloadBackend(Vehicle* vehicle);

    QString id() const override { return QStringLiteral("MAVLink"); }

    QString name() const override;
    bool isAvailable() const override;

    bool isNetwork() const override { return false; }

    bool supports(PayloadTypes::Feature feature) const override;

    PayloadTypes::CommandResult setAttitude(double pitchDeg, double yawDeg) override;
    PayloadTypes::CommandResult setRate(double pitchRateDegS, double yawRateDegS) override;
    PayloadTypes::CommandResult center() override;
    PayloadTypes::CommandResult setYawLock(bool lock) override;
    PayloadTypes::CommandResult setRetract(bool retract) override;
    PayloadTypes::CommandResult onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag) override;
    PayloadTypes::CommandResult toggleVideoRecording() override;
    PayloadTypes::CommandResult takePhoto() override;
    PayloadTypes::CommandResult setZoomLevel(double level) override;
    PayloadTypes::CommandResult setViewMode(PayloadTypes::ViewMode mode) override;
    PayloadTypes::CommandResult setTrackingEnabled(bool enabled) override;
    PayloadTypes::CommandResult trackPoint(const QPointF& point) override;
    PayloadTypes::CommandResult trackRectangle(const QRectF& rectangle) override;
    PayloadTypes::CommandResult stopTracking() override;
    PayloadTypes::ViewMode viewMode() const override;
    bool trackingEnabled() const override;
    double absolutePitch() const override;
    double bodyYaw() const override;
    double absoluteYaw() const override;
    bool yawLock() const override;
    double zoomLevel() const override;

private:
    Gimbal* _activeGimbal() const;
    MavlinkCameraControlInterface* _camera() const;
    void _connectSignals();

    Vehicle* _vehicle = nullptr;
};
