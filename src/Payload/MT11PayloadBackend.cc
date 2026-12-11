#include "MT11PayloadBackend.h"

#include <QtNetwork/QHostAddress>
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
