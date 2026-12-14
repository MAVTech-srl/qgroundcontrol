#include "MavlinkPayloadBackend.h"

#include "Gimbal.h"
#include "GimbalController.h"
#include "MavlinkCameraControlInterface.h"
#include "QGCCameraManager.h"
#include "QmlObjectListModel.h"
#include "Vehicle.h"

MavlinkPayloadBackend::MavlinkPayloadBackend(Vehicle* vehicle) : PayloadBackend(vehicle), _vehicle(vehicle)
{
    _connectSignals();
}

QString MavlinkPayloadBackend::name() const
{
    if (MavlinkCameraControlInterface* camera = _camera()) {
        return camera->modelName();
    }
    return QStringLiteral("MAVLink payload");
}

bool MavlinkPayloadBackend::isAvailable() const
{
    return _activeGimbal() || _camera();
}

bool MavlinkPayloadBackend::supports(PayloadTypes::Feature feature) const
{
    Gimbal* gimbal = _activeGimbal();
    MavlinkCameraControlInterface* camera = _camera();
    switch (feature) {
        case PayloadTypes::Feature::Attitude:
        case PayloadTypes::Feature::AttitudeRate:
        case PayloadTypes::Feature::Center:
            return gimbal != nullptr;
        case PayloadTypes::Feature::YawLock:
            return gimbal && gimbal->supportsYawLock();
        case PayloadTypes::Feature::Retract:
            return gimbal && gimbal->supportsRetract();
        case PayloadTypes::Feature::Zoom:
            return camera && camera->hasZoom();
        case PayloadTypes::Feature::Photo:
            return camera && camera->capturePhotosState() != MavlinkCameraControlInterface::CapturePhotosStateDisabled;
        case PayloadTypes::Feature::VideoRecording:
            return camera && camera->captureVideoState() != MavlinkCameraControlInterface::CaptureVideoStateDisabled;
        case PayloadTypes::Feature::ThermalView:
        case PayloadTypes::Feature::SplitView:
            return camera && camera->thermalStreamInstance();
        case PayloadTypes::Feature::PointTracking:
            return camera && camera->supportsTrackingPoint();
        case PayloadTypes::Feature::RectangleTracking:
            return camera && camera->supportsTrackingRect();
        case PayloadTypes::Feature::VisibleView:
            return camera && camera->hasVideoStream();
        case PayloadTypes::Feature::ThermalPalette:
        case PayloadTypes::Feature::Rangefinder:
            return false;
    }
    return false;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::setAttitude(double pitchDeg, double yawDeg)
{
    GimbalController* controller = _vehicle ? _vehicle->gimbalController() : nullptr;
    if (!controller || !_activeGimbal()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (_activeGimbal()->gimbalOthersHaveControl()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    controller->sendPitchBodyYaw(static_cast<float>(pitchDeg), static_cast<float>(yawDeg));
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::setRate(double pitchRateDegS, double yawRateDegS)
{
    GimbalController* controller = _vehicle ? _vehicle->gimbalController() : nullptr;
    if (!controller || !_activeGimbal()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (_activeGimbal()->gimbalOthersHaveControl()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    _activeGimbal()->setPitchRate(static_cast<float>(pitchRateDegS));
    _activeGimbal()->setYawRate(static_cast<float>(yawRateDegS));
    controller->sendRate();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::center()
{
    GimbalController* controller = _vehicle ? _vehicle->gimbalController() : nullptr;
    if (!controller || !_activeGimbal()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (_activeGimbal()->gimbalOthersHaveControl()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    controller->centerGimbal();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::setYawLock(bool lock)
{
    GimbalController* controller = _vehicle ? _vehicle->gimbalController() : nullptr;
    if (!controller || !_activeGimbal() || _activeGimbal()->gimbalOthersHaveControl()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    controller->setGimbalYawLock(lock);
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::setRetract(bool retract)
{
    GimbalController* controller = _vehicle ? _vehicle->gimbalController() : nullptr;
    if (!controller || !_activeGimbal() || _activeGimbal()->gimbalOthersHaveControl()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    controller->setGimbalRetract(retract);
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag)
{
    GimbalController* controller = _vehicle ? _vehicle->gimbalController() : nullptr;
    if (!controller || !_activeGimbal()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (_activeGimbal()->gimbalOthersHaveControl()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    controller->gimbalOnScreenControl(panPct, tiltPct, clickAndPoint, clickAndDrag, false);
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::toggleVideoRecording()
{
    if (!_camera()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    return _camera()->toggleVideoRecording() ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::takePhoto()
{
    if (!_camera()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (_camera()->capturePhotosState() == MavlinkCameraControlInterface::CapturePhotosStateCapturingMultiplePhotos) {
        return _camera()->stopTakePhoto() ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
    }
    return _camera()->takePhoto() ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::setZoomLevel(double level)
{
    MavlinkCameraControlInterface* camera = _camera();
    if (!camera || !camera->hasZoom()) {
        return PayloadTypes::CommandResult::Unsupported;
    }
    camera->setZoomLevel(level);
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::setViewMode(PayloadTypes::ViewMode mode)
{
    MavlinkCameraControlInterface* camera = _camera();
    if (!camera || !camera->thermalStreamInstance()) {
        return PayloadTypes::CommandResult::Unsupported;
    }
    if (mode == PayloadTypes::ViewMode::Visible) {
        camera->setThermalMode(MavlinkCameraControlInterface::THERMAL_OFF);
        return PayloadTypes::CommandResult::Accepted;
    }
    if (mode == PayloadTypes::ViewMode::Thermal) {
        camera->setThermalMode(MavlinkCameraControlInterface::THERMAL_FULL);
        return PayloadTypes::CommandResult::Accepted;
    }
    if (mode == PayloadTypes::ViewMode::SideBySide || mode == PayloadTypes::ViewMode::PictureInPicture) {
        camera->setThermalMode(mode == PayloadTypes::ViewMode::SideBySide ? MavlinkCameraControlInterface::THERMAL_PIP : MavlinkCameraControlInterface::THERMAL_PIP);
        return PayloadTypes::CommandResult::Accepted;
    }
    return PayloadTypes::CommandResult::Unsupported;
}

PayloadTypes::ViewMode MavlinkPayloadBackend::viewMode() const
{
    MavlinkCameraControlInterface* camera = _camera();
    if (!camera) {
        return PayloadTypes::ViewMode::Visible;
    }
    switch (camera->thermalMode()) {
        case MavlinkCameraControlInterface::THERMAL_FULL:
            return PayloadTypes::ViewMode::Thermal;
        case MavlinkCameraControlInterface::THERMAL_PIP:
        case MavlinkCameraControlInterface::THERMAL_BLEND:
            return PayloadTypes::ViewMode::SideBySide;
        case MavlinkCameraControlInterface::THERMAL_OFF:
        default:
            return PayloadTypes::ViewMode::Visible;
    }
}

bool MavlinkPayloadBackend::trackingEnabled() const
{
    MavlinkCameraControlInterface* camera = _camera();
    return camera && camera->trackingEnabled();
}

PayloadTypes::CommandResult MavlinkPayloadBackend::setTrackingEnabled(bool enabled)
{
    MavlinkCameraControlInterface* camera = _camera();
    if (!camera || !camera->hasTracking()) {
        return PayloadTypes::CommandResult::Unsupported;
    }
    camera->setTrackingEnabled(enabled);
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::trackPoint(const QPointF& point)
{
    MavlinkCameraControlInterface* camera = _camera();
    if (!camera || !camera->supportsTrackingPoint()) {
        return PayloadTypes::CommandResult::Unsupported;
    }
    camera->startTrackingPoint(point, 0.05);
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::trackRectangle(const QRectF& rectangle)
{
    MavlinkCameraControlInterface* camera = _camera();
    if (!camera || !camera->supportsTrackingRect()) {
        return PayloadTypes::CommandResult::Unsupported;
    }
    camera->startTrackingRect(rectangle);
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MavlinkPayloadBackend::stopTracking()
{
    if (!_camera() || !_camera()->hasTracking()) {
        return PayloadTypes::CommandResult::Unsupported;
    }
    _camera()->stopTracking();
    return PayloadTypes::CommandResult::Accepted;
}

double MavlinkPayloadBackend::absolutePitch() const
{
    Gimbal* gimbal = _activeGimbal();
    return gimbal ? gimbal->absolutePitch()->rawValue().toDouble() : qQNaN();
}

double MavlinkPayloadBackend::bodyYaw() const
{
    Gimbal* gimbal = _activeGimbal();
    return gimbal ? gimbal->bodyYaw()->rawValue().toDouble() : qQNaN();
}

double MavlinkPayloadBackend::absoluteYaw() const
{
    Gimbal* gimbal = _activeGimbal();
    return gimbal ? gimbal->absoluteYaw()->rawValue().toDouble() : qQNaN();
}

bool MavlinkPayloadBackend::yawLock() const
{
    Gimbal* gimbal = _activeGimbal();
    return gimbal ? gimbal->yawLock() : false;
}

double MavlinkPayloadBackend::zoomLevel() const
{
    MavlinkCameraControlInterface* camera = _camera();
    return camera && camera->hasZoom() ? camera->zoomLevel() : qQNaN();
}

Gimbal* MavlinkPayloadBackend::_activeGimbal() const
{
    return _vehicle && _vehicle->gimbalController() ? _vehicle->gimbalController()->activeGimbal() : nullptr;
}

MavlinkCameraControlInterface* MavlinkPayloadBackend::_camera() const
{
    MavlinkCameraControlInterface* camera =
        _vehicle && _vehicle->cameraManager() ? _vehicle->cameraManager()->currentCameraInstance() : nullptr;
    return (camera && camera->compID() != 0) ? camera : nullptr;
}

void MavlinkPayloadBackend::_connectSignals()
{
    if (!_vehicle) {
        return;
    }
    GimbalController* controller = _vehicle->gimbalController();
    QGCCameraManager* cameraManager = _vehicle->cameraManager();
    if (controller) {
        const auto activeGimbalChanged = [this, controller]() {
            emit availabilityChanged();
            emit capabilitiesChanged();
            if (Gimbal* gimbal = controller->activeGimbal()) {
                connect(gimbal->absolutePitch(), &Fact::rawValueChanged, this, &MavlinkPayloadBackend::stateChanged, Qt::UniqueConnection);
                connect(gimbal->bodyYaw(), &Fact::rawValueChanged, this, &MavlinkPayloadBackend::stateChanged, Qt::UniqueConnection);
                connect(gimbal->absoluteYaw(), &Fact::rawValueChanged, this, &MavlinkPayloadBackend::stateChanged, Qt::UniqueConnection);
            }
            emit stateChanged();
        };
        connect(controller, &GimbalController::activeGimbalChanged, this, activeGimbalChanged);
        connect(controller->gimbals(), &QmlObjectListModel::countChanged, this, [this]() {
            emit availabilityChanged();
            emit capabilitiesChanged();
        });
        activeGimbalChanged();
    }
    if (cameraManager) {
        const auto currentCameraChanged = [this, cameraManager]() {
            emit availabilityChanged();
            emit capabilitiesChanged();
            if (MavlinkCameraControlInterface* camera = cameraManager->currentCameraInstance()) {
                connect(camera, &MavlinkCameraControlInterface::zoomLevelChanged, this, &MavlinkPayloadBackend::stateChanged, Qt::UniqueConnection);
                connect(camera, &MavlinkCameraControlInterface::thermalModeChanged, this,
                        &MavlinkPayloadBackend::stateChanged, Qt::UniqueConnection);
                connect(camera, &MavlinkCameraControlInterface::trackingEnabledChanged, this,
                        &MavlinkPayloadBackend::stateChanged, Qt::UniqueConnection);
            }
            emit stateChanged();
        };
        connect(cameraManager, &QGCCameraManager::currentCameraChanged, this, currentCameraChanged);
        currentCameraChanged();
    }
}
