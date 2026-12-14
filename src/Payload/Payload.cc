#include "Payload.h"

#include <QtCore/QtMath>
#include <algorithm>
#include <utility>

#include "QGCLoggingCategory.h"
#include "PositionManager.h"
#include "QGCGeo.h"

QGC_LOGGING_CATEGORY(PayloadLog, "Payload.Payload")

Payload::Payload(QObject* parent) : QObject(parent) {}

void Payload::addBackend(PayloadBackend* backend)
{
    if (!backend || _backends.contains(backend)) {
        return;
    }
    backend->setParent(this);
    _backends.append(backend);
    connect(backend, &PayloadBackend::availabilityChanged, this, [this, backend]() {
        emit availableChanged();
        emit stateChanged();
        emit capabilitiesChanged();
        if (_lastAvailableBackend == backend) {
            _lastAvailableBackend = nullptr;
        }
    });
    connect(backend, &PayloadBackend::capabilitiesChanged, this, &Payload::capabilitiesChanged);
    connect(backend, &PayloadBackend::stateChanged, this, &Payload::stateChanged);
    connect(backend, &PayloadBackend::captureStateChanged, this, &Payload::captureStateChanged);
    connect(backend, &PayloadBackend::availabilityChanged, this, &Payload::captureStateChanged);
    connect(backend, &PayloadBackend::capabilitiesChanged, this, &Payload::captureStateChanged);
    connect(backend, &PayloadBackend::photoCaptured, this, [this, backend]() {
        if (backend == _availableBackend(PayloadTypes::Feature::Photo)) {
            emit networkPhotoCaptured();
        }
    });
    emit availableChanged();
    emit capabilitiesChanged();
    emit captureStateChanged();
}

bool Payload::available() const
{
    return std::any_of(_backends.cbegin(), _backends.cend(), [](const PayloadBackend* backend) { return backend->isAvailable(); });
}

QString Payload::name() const
{
    if (auto* backend = _availableBackend(PayloadTypes::Feature::Photo)) {
        return backend->name();
    }
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable()) {
            return backend->name();
        }
    }
    return tr("Payload");
}

QString Payload::activeTransport() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable()) {
            return backend->id();
        }
    }
    return {};
}

bool Payload::isNetwork() const
{
    return std::any_of(_backends.cbegin(), _backends.cend(), [](const PayloadBackend* backend) { return backend->isAvailable() && backend->isNetwork(); });
}

bool Payload::_supports(PayloadTypes::Feature feature) const
{
    return std::any_of(_backends.cbegin(), _backends.cend(), [feature](const PayloadBackend* backend) {
        return backend->isAvailable() && backend->supports(feature);
    });
}

bool Payload::supportsAttitude() const
{
    return _supports(PayloadTypes::Feature::Attitude);
}

bool Payload::supportsRate() const
{
    return _supports(PayloadTypes::Feature::AttitudeRate);
}

bool Payload::supportsYawLock() const
{
    return _supports(PayloadTypes::Feature::YawLock);
}

bool Payload::supportsRetract() const
{
    return _supports(PayloadTypes::Feature::Retract);
}

bool Payload::supportsAcquireControl() const
{
    return false;
}

bool Payload::supportsZoom() const
{
    return _supports(PayloadTypes::Feature::Zoom);
}

bool Payload::supportsPhoto() const
{
    return _supports(PayloadTypes::Feature::Photo);
}

bool Payload::supportsVideoRecording() const
{
    return _supports(PayloadTypes::Feature::VideoRecording);
}

int Payload::networkPhotoCount() const
{
    const PayloadBackend* const backend = _availableBackend(PayloadTypes::Feature::Photo);
    return backend && backend->isNetwork() ? backend->capturedPhotoCount() : -1;
}

qint64 Payload::networkRecordingStartedAt() const
{
    const PayloadBackend* const backend = _availableBackend(PayloadTypes::Feature::VideoRecording);
    return backend && backend->isNetwork() ? backend->recordingStartedAt() : -1;
}

bool Payload::supportsVisibleView() const
{
    return _supports(PayloadTypes::Feature::VisibleView);
}

bool Payload::supportsThermalView() const
{
    return _supports(PayloadTypes::Feature::ThermalView);
}

bool Payload::supportsSplitView() const
{
    return _supports(PayloadTypes::Feature::SplitView);
}

bool Payload::supportsViewCycling() const
{
    return supportsVisibleView() && supportsThermalView() && supportsSplitView();
}

bool Payload::supportsThermalPalette() const
{
    return _supports(PayloadTypes::Feature::ThermalPalette);
}

bool Payload::supportsTracking() const
{
    return supportsPointTracking() || supportsRectangleTracking();
}

bool Payload::supportsPointTracking() const
{
    return _supports(PayloadTypes::Feature::PointTracking);
}

bool Payload::supportsRectangleTracking() const
{
    return _supports(PayloadTypes::Feature::RectangleTracking);
}

bool Payload::trackingEnabled() const
{
    if (PayloadBackend* const backend = _availableBackend(PayloadTypes::Feature::PointTracking)) {
        return backend->trackingEnabled();
    }
    if (PayloadBackend* const backend = _availableBackend(PayloadTypes::Feature::RectangleTracking)) {
        return backend->trackingEnabled();
    }
    return false;
}

bool Payload::supportsRangefinder() const
{
    return _supports(PayloadTypes::Feature::Rangefinder);
}

PayloadBackend* Payload::_availableBackend(PayloadTypes::Feature feature) const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(feature)) {
            return backend;
        }
    }
    return nullptr;
}

template <typename Function>
PayloadTypes::CommandResult Payload::_dispatch(PayloadTypes::Feature feature, Function&& function)
{
    PayloadTypes::CommandResult lastResult = PayloadTypes::CommandResult::Unsupported;
    bool backendFound = false;
    for (PayloadBackend* backend : _backends) {
        if (!backend->isAvailable() || !backend->supports(feature)) {
            continue;
        }
        backendFound = true;
        _lastAvailableBackend = backend;
        lastResult = function(*backend);
        if (lastResult == PayloadTypes::CommandResult::Accepted || lastResult == PayloadTypes::CommandResult::Busy || lastResult == PayloadTypes::CommandResult::Ambiguous || lastResult == PayloadTypes::CommandResult::ProtocolError) {
            if (lastResult != PayloadTypes::CommandResult::Accepted) {
                qCWarning(PayloadLog) << "Payload command stopped for backend:" << backend->id() << "feature:" << static_cast<int>(feature) << "result:" << static_cast<int>(lastResult);
            }
            return lastResult;
        }
        qCDebug(PayloadLog) << "Falling back after backend:" << backend->id() << "feature:" << static_cast<int>(feature) << "result:" << static_cast<int>(lastResult);
    }
    if (!backendFound) {
        qCWarning(PayloadLog) << "No backend available for feature:" << static_cast<int>(feature);
    }
    return lastResult;
}

int Payload::center()
{
    return static_cast<int>(
        _dispatch(PayloadTypes::Feature::Center, [](PayloadBackend& backend) { return backend.center(); }));
}

int Payload::setYawLock(bool lock)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::YawLock, [lock](PayloadBackend& backend) { return backend.setYawLock(lock); }));
}

int Payload::setRetract(bool retract)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::Retract, [retract](PayloadBackend& backend) { return backend.setRetract(retract); }));
}

int Payload::setAttitude(double pitchDeg, double yawDeg)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::Attitude, [pitchDeg, yawDeg](PayloadBackend& backend) {
        return backend.setAttitude(pitchDeg, yawDeg);
    }));
}

int Payload::setRate(double pitchRateDegS, double yawRateDegS)
{
    const bool stopping = pitchRateDegS == 0.0 && yawRateDegS == 0.0;
    // Stop the backend that received the motion command, even if a different backend is now preferred.
    if (stopping && _rateBackend) {
        return static_cast<int>(std::exchange(_rateBackend, nullptr)->setRate(0.0, 0.0));
    }

    return static_cast<int>(_dispatch(PayloadTypes::Feature::AttitudeRate, [&](PayloadBackend& backend) {
        if (_rateBackend && _rateBackend != &backend) {
            std::exchange(_rateBackend, nullptr)->setRate(0.0, 0.0);
        }
        const auto result = backend.setRate(pitchRateDegS, yawRateDegS);
        if (!stopping &&
            (result == PayloadTypes::CommandResult::Accepted || result == PayloadTypes::CommandResult::ProtocolError)) {
            _rateBackend = &backend;
        }
        return result;
    }));
}

int Payload::onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::Attitude, [panPct, tiltPct, clickAndPoint, clickAndDrag](PayloadBackend& backend) {
        return backend.onScreenControl(panPct, tiltPct, clickAndPoint, clickAndDrag);
    }));
}

int Payload::takePhoto()
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::Photo, [](PayloadBackend& backend) { return backend.takePhoto(); }));
}

int Payload::toggleVideoRecording()
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::VideoRecording, [](PayloadBackend& backend) { return backend.toggleVideoRecording(); }));
}

int Payload::setZoomLevel(double level)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::Zoom, [level](PayloadBackend& backend) { return backend.setZoomLevel(level); }));
}

int Payload::setViewMode(int viewMode)
{
    const auto mode = static_cast<PayloadTypes::ViewMode>(viewMode);
    PayloadTypes::Feature feature = PayloadTypes::Feature::VisibleView;
    if (mode == PayloadTypes::ViewMode::Thermal) {
        feature = PayloadTypes::Feature::ThermalView;
    } else if (mode == PayloadTypes::ViewMode::SideBySide || mode == PayloadTypes::ViewMode::PictureInPicture) {
        feature = PayloadTypes::Feature::SplitView;
    }
    return static_cast<int>(_dispatch(feature, [mode](PayloadBackend& backend) { return backend.setViewMode(mode); }));
}

int Payload::cycleViewMode()
{
    const auto current = static_cast<PayloadTypes::ViewMode>(viewMode());
    const auto next = (current == PayloadTypes::ViewMode::Visible) ? PayloadTypes::ViewMode::Thermal : (current == PayloadTypes::ViewMode::Thermal) ? PayloadTypes::ViewMode::SideBySide : PayloadTypes::ViewMode::Visible;
    return setViewMode(static_cast<int>(next));
}

int Payload::setThermalPalette(int palette)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::ThermalPalette, [palette](PayloadBackend& backend) {
        return backend.setThermalPalette(palette);
    }));
}

int Payload::setTrackingEnabled(bool enabled)
{
    const PayloadTypes::Feature feature = _availableBackend(PayloadTypes::Feature::PointTracking)
                                             ? PayloadTypes::Feature::PointTracking
                                             : PayloadTypes::Feature::RectangleTracking;
    return static_cast<int>(
        _dispatch(feature, [enabled](PayloadBackend& backend) { return backend.setTrackingEnabled(enabled); }));
}

int Payload::viewMode() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::VisibleView) &&
            backend->supports(PayloadTypes::Feature::ThermalView) &&
            backend->supports(PayloadTypes::Feature::SplitView)) {
            return static_cast<int>(backend->viewMode());
        }
    }
    return static_cast<int>(PayloadTypes::ViewMode::Visible);
}

int Payload::trackPoint(const QPointF& point)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::PointTracking, [point](PayloadBackend& backend) { return backend.trackPoint(point); }));
}

int Payload::trackRectangle(const QRectF& rectangle)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::RectangleTracking, [rectangle](PayloadBackend& backend) {
        return backend.trackRectangle(rectangle);
    }));
}

int Payload::stopTracking()
{
    const PayloadTypes::Feature feature = _availableBackend(PayloadTypes::Feature::PointTracking) ? PayloadTypes::Feature::PointTracking : PayloadTypes::Feature::RectangleTracking;
    return static_cast<int>(_dispatch(feature, [](PayloadBackend& backend) { return backend.stopTracking(); }));
}

int Payload::setRangefinderEnabled(bool enabled)
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::Rangefinder, [enabled](PayloadBackend& backend) {
        return backend.setRangefinderEnabled(enabled);
    }));
}

int Payload::measureRange()
{
    return static_cast<int>(_dispatch(PayloadTypes::Feature::Rangefinder, [](PayloadBackend& backend) { return backend.measureRange(); }));
}

double Payload::pitch() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::Attitude)) {
            const double value = backend->absolutePitch();
            if (std::isfinite(value)) {
                return value;
            }
        }
    }
    return qQNaN();
}

double Payload::bodyYaw() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::Attitude)) {
            const double value = backend->bodyYaw();
            if (std::isfinite(value)) {
                return value;
            }
        }
    }
    return qQNaN();
}

double Payload::absoluteYaw() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::Attitude)) {
            const double value = backend->absoluteYaw();
            if (std::isfinite(value)) {
                return value;
            }
        }
    }
    return qQNaN();
}

double Payload::zoomLevel() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::Zoom)) {
            const double value = backend->zoomLevel();
            if (std::isfinite(value)) {
                return value;
            }
        }
    }
    return qQNaN();
}

bool Payload::yawLock() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::YawLock)) {
            return backend->yawLock();
        }
    }
    return false;
}

bool Payload::retracted() const
{
    return false;
}

bool Payload::haveControl() const
{
    return available();
}

double Payload::range() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::Rangefinder)) {
            const double value = backend->range();
            if (std::isfinite(value)) {
                return value;
            }
        }
    }
    return qQNaN();
}

bool Payload::rangefinderEnabled() const
{
    if (PayloadBackend* const backend = _availableBackend(PayloadTypes::Feature::Rangefinder)) {
        return backend->rangefinderEnabled();
    }
    return false;
}

QGeoCoordinate Payload::targetCoordinate() const
{
    for (PayloadBackend* backend : _backends) {
        if (backend->isAvailable() && backend->supports(PayloadTypes::Feature::Rangefinder)) {
            const QGeoCoordinate coordinate = backend->targetCoordinate();
            if (coordinate.isValid()) {
                return coordinate;
            }
        }
    }
    return {};
}

QString Payload::targetCoordinateString() const
{
    const QGeoCoordinate coordinate = targetCoordinate();
    if (!coordinate.isValid() || coordinate.type() != QGeoCoordinate::Coordinate3D) {
        return {};
    }
    const QString mgrs = QGCGeo::convertGeoToMGRS(coordinate);
    if (mgrs.isEmpty() || !std::isfinite(coordinate.altitude())) {
        return {};
    }
    return tr("%1  %2 m AMSL").arg(mgrs, QString::number(coordinate.altitude(), 'f', 1));
}

double Payload::targetTrueHeading() const
{
    const QGeoCoordinate target = targetCoordinate();
    const QGeoCoordinate gcs = QGCPositionManager::instance()->gcsPosition();
    return target.isValid() && gcs.isValid() ? gcs.azimuthTo(target) : qQNaN();
}

double Payload::targetDistanceFromGcs() const
{
    const QGeoCoordinate target = targetCoordinate();
    const QGeoCoordinate gcs = QGCPositionManager::instance()->gcsPosition();
    return target.isValid() && gcs.isValid() ? QGCGeo::geodesicDistance(gcs, target) : qQNaN();
}

double Payload::targetAltitudeDeltaFromGcs() const
{
    const QGeoCoordinate target = targetCoordinate();
    const QGeoCoordinate gcs = QGCPositionManager::instance()->gcsPosition();
    if (!target.isValid() || !gcs.isValid() || gcs.type() != QGeoCoordinate::Coordinate3D ||
        !std::isfinite(target.altitude()) || !std::isfinite(gcs.altitude())) {
        return qQNaN();
    }
    return target.altitude() - gcs.altitude();
}
