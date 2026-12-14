#pragma once

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QRectF>
#include <QtPositioning/QGeoCoordinate>
#include <QtQmlIntegration/QtQmlIntegration>

#include "PayloadBackend.h"

class Payload : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QString name READ name NOTIFY stateChanged)
    Q_PROPERTY(QString activeTransport READ activeTransport NOTIFY stateChanged)
    Q_PROPERTY(bool isNetwork READ isNetwork NOTIFY stateChanged)
    Q_PROPERTY(bool supportsAttitude READ supportsAttitude NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsRate READ supportsRate NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsYawLock READ supportsYawLock NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsRetract READ supportsRetract NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsAcquireControl READ supportsAcquireControl NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsZoom READ supportsZoom NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsPhoto READ supportsPhoto NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsVideoRecording READ supportsVideoRecording NOTIFY capabilitiesChanged)
    Q_PROPERTY(int networkPhotoCount READ networkPhotoCount NOTIFY captureStateChanged)
    Q_PROPERTY(qint64 networkRecordingStartedAt READ networkRecordingStartedAt NOTIFY captureStateChanged)
    Q_PROPERTY(bool supportsVisibleView READ supportsVisibleView NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsThermalView READ supportsThermalView NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsSplitView READ supportsSplitView NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsViewCycling READ supportsViewCycling NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsThermalPalette READ supportsThermalPalette NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsTracking READ supportsTracking NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsPointTracking READ supportsPointTracking NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool supportsRectangleTracking READ supportsRectangleTracking NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool trackingEnabled READ trackingEnabled NOTIFY stateChanged)
    Q_PROPERTY(bool supportsRangefinder READ supportsRangefinder NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool rangefinderEnabled READ rangefinderEnabled NOTIFY stateChanged)
    Q_PROPERTY(double pitch READ pitch NOTIFY stateChanged)
    Q_PROPERTY(double bodyYaw READ bodyYaw NOTIFY stateChanged)
    Q_PROPERTY(double absoluteYaw READ absoluteYaw NOTIFY stateChanged)
    Q_PROPERTY(double zoomLevel READ zoomLevel NOTIFY stateChanged)
    Q_PROPERTY(bool yawLock READ yawLock NOTIFY stateChanged)
    Q_PROPERTY(bool retracted READ retracted NOTIFY stateChanged)
    Q_PROPERTY(bool haveControl READ haveControl NOTIFY stateChanged)
    Q_PROPERTY(double range READ range NOTIFY stateChanged)
    Q_PROPERTY(int viewMode READ viewMode NOTIFY stateChanged)
    Q_PROPERTY(QGeoCoordinate targetCoordinate READ targetCoordinate NOTIFY stateChanged)
    Q_PROPERTY(QString targetCoordinateString READ targetCoordinateString NOTIFY stateChanged)
    Q_PROPERTY(double targetTrueHeading READ targetTrueHeading NOTIFY stateChanged)
    Q_PROPERTY(double targetDistanceFromGcs READ targetDistanceFromGcs NOTIFY stateChanged)
    Q_PROPERTY(double targetAltitudeDeltaFromGcs READ targetAltitudeDeltaFromGcs NOTIFY stateChanged)

public:
    explicit Payload(QObject* parent = nullptr);

    void addBackend(PayloadBackend* backend);

    bool available() const;
    QString name() const;
    QString activeTransport() const;
    bool isNetwork() const;
    bool supportsAttitude() const;
    bool supportsRate() const;
    bool supportsYawLock() const;
    bool supportsRetract() const;
    bool supportsAcquireControl() const;
    bool supportsZoom() const;
    bool supportsPhoto() const;
    bool supportsVideoRecording() const;
    // Negative when the corresponding control is not routed to a network camera.
    int networkPhotoCount() const;
    qint64 networkRecordingStartedAt() const;
    bool supportsVisibleView() const;
    bool supportsThermalView() const;
    bool supportsSplitView() const;
    bool supportsViewCycling() const;
    bool supportsThermalPalette() const;
    bool supportsTracking() const;
    bool supportsPointTracking() const;
    bool supportsRectangleTracking() const;
    bool trackingEnabled() const;
    bool supportsRangefinder() const;
    bool rangefinderEnabled() const;
    double pitch() const;
    double bodyYaw() const;
    double absoluteYaw() const;
    double zoomLevel() const;
    bool yawLock() const;
    bool retracted() const;
    bool haveControl() const;
    double range() const;
    int viewMode() const;
    QGeoCoordinate targetCoordinate() const;
    QString targetCoordinateString() const;
    double targetTrueHeading() const;
    double targetDistanceFromGcs() const;
    double targetAltitudeDeltaFromGcs() const;

    Q_INVOKABLE int center();
    Q_INVOKABLE int setYawLock(bool lock);
    Q_INVOKABLE int setRetract(bool retract);
    Q_INVOKABLE int setAttitude(double pitchDeg, double yawDeg);
    Q_INVOKABLE int setRate(double pitchRateDegS, double yawRateDegS);
    Q_INVOKABLE int onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag);
    Q_INVOKABLE int takePhoto();
    Q_INVOKABLE int toggleVideoRecording();
    Q_INVOKABLE int setZoomLevel(double level);
    Q_INVOKABLE int setViewMode(int viewMode);
    Q_INVOKABLE int cycleViewMode();
    Q_INVOKABLE int setThermalPalette(int palette);
    Q_INVOKABLE int setTrackingEnabled(bool enabled);
    Q_INVOKABLE int trackPoint(const QPointF& point);
    Q_INVOKABLE int trackRectangle(const QRectF& rectangle);
    Q_INVOKABLE int stopTracking();
    Q_INVOKABLE int setRangefinderEnabled(bool enabled);
    Q_INVOKABLE int measureRange();

signals:
    void availableChanged();
    void capabilitiesChanged();
    void stateChanged();
    void captureStateChanged();
    void networkPhotoCaptured();

private:
    bool _supports(PayloadTypes::Feature feature) const;
    PayloadBackend* _availableBackend(PayloadTypes::Feature feature) const;
    PayloadBackend* _lastAvailableBackend = nullptr;
    PayloadBackend* _rateBackend = nullptr;
    QList<PayloadBackend*> _backends;

    template <typename Function> PayloadTypes::CommandResult _dispatch(PayloadTypes::Feature feature, Function&& function);
};
