#include "MT11PayloadBackend.h"

#include <QtNetwork/QHostAddress>
#include <QtCore/QtMath>
#include <algorithm>
#include <cmath>
#include <limits>

#include "GimbalControllerSettings.h"
#include "MultiVehicleManager.h"
#include "NetworkPayloadDiscovery.h"
#include "QGCLoggingCategory.h"
#include "SettingsManager.h"
#include "SiyiProtocol.h"
#include "Vehicle.h"
#include "VideoManager.h"

QGC_LOGGING_CATEGORY(Mt11PayloadLog, "Payload.Mt11")

MT11PayloadBackend::MT11PayloadBackend(Vehicle* vehicle, NetworkPayloadDiscovery* discovery) : PayloadBackend(vehicle), _vehicle(vehicle)
{
    if (_vehicle) {
        connect(_vehicle->heading(), &Fact::rawValueChanged, this, &MT11PayloadBackend::stateChanged);
    }
    if (discovery) {
        _host = discovery->host();
        connect(discovery, &NetworkPayloadDiscovery::hostChanged, this, [this, discovery]() {
            _host = discovery->host();
            _setAvailable(false);
        });
        connect(discovery, &NetworkPayloadDiscovery::identified, this, &MT11PayloadBackend::_identified);
        connect(discovery, &NetworkPayloadDiscovery::unavailable, this, [this]() { _setAvailable(false); });
    }
    connect(&_socket, &QUdpSocket::readyRead, this, [this]() {
        const bool active = isAvailable() && (!_vehicle || MultiVehicleManager::instance()->activeVehicle() == _vehicle);
        SiyiProtocol::readCaptureReplies(_socket, active ? QHostAddress(_host) : QHostAddress(), *this);
    });
    _recordingStatusTimer.setInterval(1000);
    connect(&_recordingStatusTimer, &QTimer::timeout, this, [this]() {
        if (!_vehicle || MultiVehicleManager::instance()->activeVehicle() == _vehicle) {
            _sendPacket(SiyiProtocol::recordingStatusRequest());
        }
    });
    _zoomTimer.setInterval(500);
    _zoomTimer.setSingleShot(true);
    connect(&_zoomTimer, &QTimer::timeout, this, [this]() {
        if (isAvailable() && _sendPacket(_zoomPacket(_pendingZoomLevel))) {
            _zoomLevel = _pendingZoomLevel;
            emit stateChanged();
        }
    });
    _rateTimer.setInterval(500);
    connect(&_rateTimer, &QTimer::timeout, this, [this]() {
        if (isAvailable()) {
            _sendPacket(_ratePacket(_yawRate, _pitchRate));
        }
    });
    _rangefinderTimer.setInterval(500);
    connect(&_rangefinderTimer, &QTimer::timeout, this, [this]() {
        if (isAvailable() && _rangefinderEnabled) {
            measureRange();
        }
    });
    _targetSolutionTimer.setInterval(1000);
    connect(&_targetSolutionTimer, &QTimer::timeout, this, [this]() {
        if (isAvailable() && _rangefinderEnabled) {
            _sendPacket(_attitudeRequestPacket());
        }
    });
}

bool MT11PayloadBackend::isAvailable() const
{
    return _available;
}

bool MT11PayloadBackend::supports(PayloadTypes::Feature feature) const
{
    switch (feature) {
        case PayloadTypes::Feature::Attitude:
        case PayloadTypes::Feature::AttitudeRate:
        case PayloadTypes::Feature::Center:
        case PayloadTypes::Feature::YawLock:
        case PayloadTypes::Feature::Photo:
        case PayloadTypes::Feature::VideoRecording:
        case PayloadTypes::Feature::Zoom:
        case PayloadTypes::Feature::VisibleView:
        case PayloadTypes::Feature::ThermalView:
        case PayloadTypes::Feature::SplitView:
        case PayloadTypes::Feature::ThermalPalette:
        case PayloadTypes::Feature::PointTracking:
        case PayloadTypes::Feature::RectangleTracking:
        case PayloadTypes::Feature::Rangefinder:
            return true;
        default:
            return false;
    }
}

PayloadTypes::CommandResult MT11PayloadBackend::setAttitude(double pitchDeg, double yawDeg)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (!_sendPacket(_attitudePacket(yawDeg, pitchDeg))) {
        return PayloadTypes::CommandResult::ProtocolError;
    }
    _pitchDeg = pitchDeg;
    _yawDeg = yawDeg;
    emit stateChanged();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::setRate(double pitchRateDegS, double yawRateDegS)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    _pitchRate = pitchRateDegS;
    _yawRate = yawRateDegS;
    if (qFuzzyIsNull(_pitchRate) && qFuzzyIsNull(_yawRate)) {
        _rateTimer.stop();
    }
    if (!_sendPacket(_ratePacket(_yawRate, _pitchRate))) {
        return PayloadTypes::CommandResult::ProtocolError;
    }
    if (!qFuzzyIsNull(_pitchRate) || !qFuzzyIsNull(_yawRate)) {
        _rateTimer.start();
    }
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::center()
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    static const QByteArray centerPacket = QByteArray::fromHex("55 66 01 01 00 00 00 08 01 D1 12");
    if (!_sendPacket(centerPacket)) {
        return PayloadTypes::CommandResult::ProtocolError;
    }
    _pitchDeg = 0.0;
    _yawDeg = 0.0;
    emit stateChanged();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::setYawLock(bool lock)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    static const QByteArray lockPacket = QByteArray::fromHex("55 66 01 01 00 00 00 0C 03 57 FE");
    static const QByteArray followPacket = QByteArray::fromHex("55 66 01 01 00 00 00 0C 04 B0 8E");
    if (!_sendPacket(lock ? lockPacket : followPacket)) {
        return PayloadTypes::CommandResult::ProtocolError;
    }
    _yawLock = lock;
    emit stateChanged();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag)
{
    GimbalControllerSettings* const settings = SettingsManager::instance()->gimbalControllerSettings();
    const double pitch = std::isfinite(_pitchDeg) ? _pitchDeg : 0.0;
    const double yaw = std::isfinite(_yawDeg) ? _yawDeg : 0.0;
    if (clickAndPoint) {
        return setAttitude(
            pitch + tiltPct * settings->cameraVFov()->rawValue().toDouble() * 0.5,
            yaw + panPct * settings->cameraHFov()->rawValue().toDouble() * 0.5
        );
    }
    if (clickAndDrag) {
        constexpr double dragIntervalSeconds = 0.1;
        const double speed = settings->cameraSlideSpeed()->rawValue().toDouble();
        return setAttitude(pitch + tiltPct * speed * dragIntervalSeconds, yaw + panPct * speed * dragIntervalSeconds);
    }
    return PayloadTypes::CommandResult::Unsupported;
}

PayloadTypes::CommandResult MT11PayloadBackend::toggleVideoRecording()
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    static const QByteArray packet = QByteArray::fromHex("55 66 01 01 00 00 00 0C 02 76 EE");
    return _sendPacket(packet) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MT11PayloadBackend::takePhoto()
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    static const QByteArray packet = QByteArray::fromHex("55 66 01 01 00 00 00 0C 00 34 CE");
    return _sendPacket(packet) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MT11PayloadBackend::setZoomLevel(double level)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    _pendingZoomLevel = std::clamp(level, 0.0, 100.0);
    _zoomTimer.start();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::setViewMode(PayloadTypes::ViewMode mode)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    const QByteArray packet =
        mode == PayloadTypes::ViewMode::Visible ? QByteArray::fromHex("55 66 01 02 00 00 00 11 00 02 70 F5")
        : mode == PayloadTypes::ViewMode::Thermal ? QByteArray::fromHex("55 66 01 02 00 00 00 11 02 00 50 B3")
                                                   : QByteArray::fromHex("55 66 01 02 00 00 00 11 03 02 23 A0");
    if (!_sendPacket(packet)) {
        return PayloadTypes::CommandResult::ProtocolError;
    }
    _viewMode = mode;
    emit stateChanged();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::setThermalPalette(int palette)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    return _sendPacket(_thermalPalettePacket(palette)) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MT11PayloadBackend::setTrackingEnabled(bool enabled)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (!_sendPacket(_trackingModePacket(enabled))) {
        return PayloadTypes::CommandResult::ProtocolError;
    }
    _trackingEnabled = enabled;
    emit stateChanged();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::trackPoint(const QPointF& point)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    const QSize size = VideoManager::instance()->videoSize();
    const QSize videoSize = size.isValid() ? size : QSize(1280, 720);
    return _sendPacket(_trackingPointPacket(point, videoSize)) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MT11PayloadBackend::trackRectangle(const QRectF& rectangle)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    const QSize size = VideoManager::instance()->videoSize();
    const QSize videoSize = size.isValid() ? size : QSize(1280, 720);
    return _sendPacket(_trackingRectanglePacket(rectangle, videoSize)) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MT11PayloadBackend::stopTracking()
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    return _sendPacket(_stopTrackingPacket()) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult MT11PayloadBackend::setRangefinderEnabled(bool enabled)
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (!_sendPacket(_rangefinderEnablePacket(enabled))) {
        return PayloadTypes::CommandResult::ProtocolError;
    }
    _rangefinderEnabled = enabled;
    if (enabled) {
        _rangefinderTimer.start();
        _targetSolutionTimer.start();
        measureRange();
        _sendPacket(_attitudeRequestPacket());
    } else {
        _rangefinderTimer.stop();
        _targetSolutionTimer.stop();
        _range = qQNaN();
        _targetCoordinate = {};
    }
    emit stateChanged();
    return PayloadTypes::CommandResult::Accepted;
}

PayloadTypes::CommandResult MT11PayloadBackend::measureRange()
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    if (!_rangefinderEnabled) {
        return PayloadTypes::CommandResult::Busy;
    }
    return _sendPacket(_rangefinderRequestPacket()) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

void MT11PayloadBackend::handleProtocolReply(quint8 command, const QByteArray& payload)
{
    // AI tracking mode reply
    if (command == 0x55 && payload.size() == 2) {
        const bool enabled = static_cast<quint8>(payload[0]) != 0 && static_cast<quint8>(payload[1]) == 0;
        if (_trackingEnabled != enabled) {
            _trackingEnabled = enabled;
            emit stateChanged();
        }
        if (static_cast<quint8>(payload[1]) != 0) {
            qCWarning(Mt11PayloadLog) << "AI tracking mode rejected by MT11, status:" << static_cast<quint8>(payload[1]);
        }
        return;
    }
    // Request Gimbal Attitude Data
    if (command == 0x0D && payload.size() >= 4) {
        const auto readInt16 = [&payload](qsizetype offset) {
            return static_cast<qint16>(static_cast<quint16>(
                static_cast<quint8>(payload[offset]) | (static_cast<quint8>(payload[offset + 1]) << 8)));
        };
        _yawDeg = -static_cast<double>(readInt16(0)) / 10.0;
        _pitchDeg = static_cast<double>(readInt16(2)) / 10.0;
        emit stateChanged();
        if (_rangefinderEnabled) {
            _updateTargetSolution();
        }
        return;
    }
    // Rangefinder measurement
    if (command == 0x15 && payload.size() == 2) {
        const quint16 decimeters =
            static_cast<quint16>(static_cast<quint8>(payload[0]) | (static_cast<quint8>(payload[1]) << 8));
        _range = static_cast<double>(decimeters) / 10.0;
        emit stateChanged();
        return;
    }
    // AI tracking target reply
    if (command == 0x56 && payload.size() == 1 && static_cast<quint8>(payload[0]) != 1) {
        qCWarning(Mt11PayloadLog) << "AI tracking target rejected by MT11, status:" << static_cast<quint8>(payload[0]);
    }
}

double MT11PayloadBackend::absoluteYaw() const
{
    if (!std::isfinite(_yawDeg) || !_vehicle) {
        return qQNaN();
    }
    const double heading = _yawDeg + _vehicle->heading()->rawValue().toDouble();
    const double normalized = std::fmod(heading, 360.0);
    return normalized < 0.0 ? normalized + 360.0 : normalized;
}

void MT11PayloadBackend::_identified(const QByteArray& hardwareIdPayload)
{
    const bool identified = _identifyHardwareId(hardwareIdPayload);
    qCInfo(Mt11PayloadLog) << "Identification result:" << identified << "hardwareId:" << hardwareIdPayload << "hex:" << hardwareIdPayload.toHex(' ');
    _setAvailable(identified);
}

void MT11PayloadBackend::_setAvailable(bool available)
{
    if (_available == available) {
        return;
    }
    _available = available;
    if (_available) {
        if (!std::isfinite(_pitchDeg)) {
            _pitchDeg = 0.0;
        }
        if (!std::isfinite(_yawDeg)) {
            _yawDeg = 0.0;
        }
    }
    if (_available) {
        _recordingStatusTimer.start();
    } else {
        _zoomTimer.stop();
        _recordingStatusTimer.stop();
        resetCaptureState();
        _trackingEnabled = false;
        _rangefinderEnabled = false;
        _range = qQNaN();
        _rangefinderTimer.stop();
        _targetCoordinate = {};
        _targetSolutionTimer.stop();
        _rateTimer.stop();
        _pitchRate = 0.0;
        _yawRate = 0.0;
    }
    qCDebug(Mt11PayloadLog) << "available:" << available << "host:" << _host;
    emit availabilityChanged();
    emit stateChanged();
}

bool MT11PayloadBackend::_identifyHardwareId(const QByteArray& hardwareIdPayload)
{
    static const QByteArray kMt11HardwareId = QByteArray::fromHex("38 41 30 32 32 32 37 37 37 35");
    return hardwareIdPayload.startsWith(kMt11HardwareId);
}

bool MT11PayloadBackend::_sendPacket(const QByteArray& packet)
{
    const QHostAddress destination(_host);
    if (destination.isNull()) {
        return false;
    }
    if (_socket.state() != QUdpSocket::BoundState && !_socket.bind(QHostAddress::Any, 0)) {
        qCWarning(Mt11PayloadLog) << "Could not bind command socket:" << _socket.errorString();
        return false;
    }
    const qint64 bytesWritten = _socket.writeDatagram(packet, destination, _commandPort);
    if (bytesWritten != packet.size()) {
        qCWarning(Mt11PayloadLog) << "Datagram failed:" << _socket.errorString();
        return false;
    }
    qCDebug(Mt11PayloadLog) << "Sent:" << packet.toHex(' ') << "to" << destination.toString() << _commandPort;
    return true;
}

QByteArray MT11PayloadBackend::_attitudePacket(double yawDeg, double pitchDeg)
{
    static const auto appendAngle = [](QByteArray& packet, double angle) {
        const int scaled = std::isfinite(angle) ? std::clamp(qRound(angle * 10.0), static_cast<int>(std::numeric_limits<qint16>::min()), static_cast<int>(std::numeric_limits<qint16>::max())) : 0;
        const quint16 raw = static_cast<quint16>(static_cast<qint16>(scaled));
        packet.append(static_cast<char>(raw & 0xFF));
        packet.append(static_cast<char>(raw >> 8));
    };
    QByteArray packet = QByteArray::fromHex("55 66 01 04 00 00 00 0E");
    appendAngle(packet, -yawDeg);
    appendAngle(packet, pitchDeg);
    SiyiProtocol::appendCrc(packet);
    return packet;
}

QByteArray MT11PayloadBackend::_ratePacket(double yawRateDegS, double pitchRateDegS)
{
    static const auto toRateByte = [](double rate) {
        const int clamped = std::isfinite(rate) ? std::clamp(qRound(rate), -100, 100) : 0;
        return static_cast<char>(static_cast<qint8>(clamped));
    };
    QByteArray packet = QByteArray::fromHex("55 66 01 02 00 00 00 07");
    packet.append(toRateByte(yawRateDegS));
    packet.append(toRateByte(pitchRateDegS));
    SiyiProtocol::appendCrc(packet);
    return packet;
}

QByteArray MT11PayloadBackend::_zoomPacket(double level)
{
    const int clampedLevel = std::clamp(qRound(level), 0, 100);
    const int zoomValue = 1 + qRound(clampedLevel * 29.0 / 100.0);
    QByteArray packet = QByteArray::fromHex("55 66 01 02 00 00 00 0F");
    packet.append(static_cast<char>(zoomValue));
    packet.append('\0');
    SiyiProtocol::appendCrc(packet);
    return packet;
}

QByteArray MT11PayloadBackend::_thermalPalettePacket(int palette)
{
    QByteArray packet = QByteArray::fromHex("55 66 01 01 00 00 00 1B");
    packet.append(static_cast<char>(std::clamp(palette, 0, 11)));
    SiyiProtocol::appendCrc(packet);
    return packet;
}

QByteArray MT11PayloadBackend::_trackingModePacket(bool enabled)
{
    QByteArray packet = QByteArray::fromHex("55 66 01 01 00 00 00 55");
    packet.append(static_cast<char>(enabled));
    SiyiProtocol::appendCrc(packet);
    return packet;
}

static void appendTrackingCoordinate(QByteArray& packet, double normalized, int dimension)
{
    const double clamped = std::clamp(std::isfinite(normalized) ? normalized : 0.0, 0.0, 1.0);
    const quint16 coordinate = static_cast<quint16>(std::clamp(qRound(clamped * (dimension - 1)), 0, static_cast<int>(std::numeric_limits<quint16>::max())));
    packet.append(static_cast<char>(coordinate & 0xFF));
    packet.append(static_cast<char>(coordinate >> 8));
}

QByteArray MT11PayloadBackend::_trackingPointPacket(const QPointF& point, const QSize& videoSize)
{
    QByteArray packet = QByteArray::fromHex("55 66 01 09 00 00 00 56 01");
    appendTrackingCoordinate(packet, point.x(), videoSize.width());
    appendTrackingCoordinate(packet, point.y(), videoSize.height());
    packet.append(4, '\0');
    SiyiProtocol::appendCrc(packet);
    return packet;
}

QByteArray MT11PayloadBackend::_trackingRectanglePacket(const QRectF& rectangle, const QSize& videoSize)
{
    QByteArray packet = QByteArray::fromHex("55 66 01 09 00 00 00 56 01");
    appendTrackingCoordinate(packet, rectangle.left(), videoSize.width());
    appendTrackingCoordinate(packet, rectangle.top(), videoSize.height());
    appendTrackingCoordinate(packet, rectangle.right(), videoSize.width());
    appendTrackingCoordinate(packet, rectangle.bottom(), videoSize.height());
    SiyiProtocol::appendCrc(packet);
    return packet;
}

QByteArray MT11PayloadBackend::_stopTrackingPacket()
{
    QByteArray packet = QByteArray::fromHex("55 66 01 09 00 00 00 56 00");
    packet.append(8, '\0');
    SiyiProtocol::appendCrc(packet);
    return packet;
}

QByteArray MT11PayloadBackend::_rangefinderEnablePacket(bool enabled)
{
    static const QByteArray enabledPacket = QByteArray::fromHex("55 66 01 01 00 00 00 32 01 8F F8");
    static const QByteArray disabledPacket = QByteArray::fromHex("55 66 01 01 00 00 00 32 00 AE E8");
    return enabled ? enabledPacket : disabledPacket;
}

const QByteArray& MT11PayloadBackend::_rangefinderRequestPacket()
{
    static const QByteArray packet = QByteArray::fromHex("55 66 01 00 00 00 00 15 D1 96");
    return packet;
}

const QByteArray& MT11PayloadBackend::_attitudeRequestPacket()
{
    static const QByteArray packet = QByteArray::fromHex("55 66 01 00 00 00 00 0D E8 05");
    return packet;
}

QGeoCoordinate MT11PayloadBackend::_targetCoordinateFor(const QGeoCoordinate& vehiclePosition, double range, double pitch, double azimuth)
{
    if (!vehiclePosition.isValid() || vehiclePosition.type() != QGeoCoordinate::Coordinate3D ||
        !std::isfinite(vehiclePosition.altitude()) || !std::isfinite(range) || !std::isfinite(pitch) ||
        !std::isfinite(azimuth) || range < 0.0) {
        return {};
    }

    const double pitchRadians = qDegreesToRadians(pitch);
    const double horizontalDistance = std::max(0.0, range * std::cos(pitchRadians));
    const double verticalOffset = range * std::sin(pitchRadians);
    QGeoCoordinate target = vehiclePosition.atDistanceAndAzimuth(horizontalDistance, azimuth);
    target.setAltitude(vehiclePosition.altitude() + verticalOffset);
    return target;
}

void MT11PayloadBackend::_updateTargetSolution()
{
    if (!isAvailable() || !_rangefinderEnabled || !_vehicle) {
        return;
    }
    QGeoCoordinate vehiclePosition = _vehicle->coordinate();
    const double vehicleAltitude = _vehicle->altitudeAMSL()->rawValue().toDouble();
    vehiclePosition.setAltitude(vehicleAltitude);
    const QGeoCoordinate target = _targetCoordinateFor(vehiclePosition, _range, absolutePitch(), absoluteYaw());
    if (target != _targetCoordinate) {
        _targetCoordinate = target;
        emit stateChanged();
    }
}
