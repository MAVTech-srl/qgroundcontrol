#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QObject>
#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtPositioning/QGeoCoordinate>

#include "PayloadTypes.h"

class PayloadBackend : public QObject
{
    Q_OBJECT

public:
    explicit PayloadBackend(QObject* parent = nullptr) : QObject(parent) {}

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    virtual bool isAvailable() const = 0;
    virtual bool isNetwork() const = 0;
    virtual bool supports(PayloadTypes::Feature feature) const = 0;

    virtual PayloadTypes::CommandResult setAttitude(double pitchDeg, double yawDeg)
    {
        Q_UNUSED(pitchDeg)
        Q_UNUSED(yawDeg)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult setRate(double pitchRateDegS, double yawRateDegS)
    {
        Q_UNUSED(pitchRateDegS)
        Q_UNUSED(yawRateDegS)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult center() { return PayloadTypes::CommandResult::Unsupported; }

    virtual PayloadTypes::CommandResult setYawLock(bool lock)
    {
        Q_UNUSED(lock)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult setRetract(bool retract)
    {
        Q_UNUSED(retract)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag)
    {
        Q_UNUSED(panPct)
        Q_UNUSED(tiltPct)
        Q_UNUSED(clickAndPoint)
        Q_UNUSED(clickAndDrag)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult toggleVideoRecording() { return PayloadTypes::CommandResult::Unsupported; }

    virtual PayloadTypes::CommandResult takePhoto() { return PayloadTypes::CommandResult::Unsupported; }

    virtual PayloadTypes::CommandResult setZoomLevel(double level)
    {
        Q_UNUSED(level)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult setViewMode(PayloadTypes::ViewMode mode)
    {
        Q_UNUSED(mode)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult setThermalPalette(int palette)
    {
        Q_UNUSED(palette)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult setTrackingEnabled(bool enabled)
    {
        Q_UNUSED(enabled)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult trackPoint(const QPointF& point)
    {
        Q_UNUSED(point)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult trackRectangle(const QRectF& rectangle)
    {
        Q_UNUSED(rectangle)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult stopTracking() { return PayloadTypes::CommandResult::Unsupported; }

    virtual PayloadTypes::CommandResult setRangefinderEnabled(bool enabled)
    {
        Q_UNUSED(enabled)
        return PayloadTypes::CommandResult::Unsupported;
    }

    virtual PayloadTypes::CommandResult measureRange() { return PayloadTypes::CommandResult::Unsupported; }

    virtual void handleProtocolReply(quint8 command, const QByteArray& payload)
    {
        Q_UNUSED(command)
        Q_UNUSED(payload)
    }

    virtual double absolutePitch() const { return qQNaN(); }

    virtual double bodyYaw() const { return qQNaN(); }

    virtual double absoluteYaw() const { return qQNaN(); }

    virtual bool yawLock() const { return false; }

    virtual double zoomLevel() const { return qQNaN(); }

    virtual double range() const { return qQNaN(); }

    virtual QGeoCoordinate targetCoordinate() const { return {}; }

    virtual PayloadTypes::ViewMode viewMode() const { return PayloadTypes::ViewMode::Visible; }

    virtual bool trackingEnabled() const { return false; }
    virtual bool rangefinderEnabled() const { return false; }

    int capturedPhotoCount() const { return _capturedPhotoCount; }

    qint64 recordingStartedAt() const { return _recordingStartedAt; }

    void reportPhotoCaptured()
    {
        ++_capturedPhotoCount;
        emit captureStateChanged();
        emit photoCaptured();
    }

    void reportRecording(bool recording)
    {
        if (recording != (_recordingStartedAt != 0)) {
            _recordingStartedAt = recording ? QDateTime::currentMSecsSinceEpoch() : 0;
            emit captureStateChanged();
        }
    }

    void resetCaptureState()
    {
        _capturedPhotoCount = 0;
        _recordingStartedAt = 0;
        emit captureStateChanged();
    }

signals:
    void availabilityChanged();
    void capabilitiesChanged();
    void stateChanged();
    void captureStateChanged();
    void photoCaptured();

private:
    int _capturedPhotoCount = 0;
    qint64 _recordingStartedAt = 0;
};
