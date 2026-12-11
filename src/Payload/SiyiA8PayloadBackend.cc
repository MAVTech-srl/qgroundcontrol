#include "SiyiA8PayloadBackend.h"

#include <QtNetwork/QHostAddress>
#include <algorithm>
#include <cmath>
#include <limits>

#include "GimbalControllerSettings.h"
#include "NetworkPayloadDiscovery.h"
#include "QGCLoggingCategory.h"
#include "SettingsManager.h"
#include "Vehicle.h"

QGC_LOGGING_CATEGORY(SiyiA8PayloadLog, "Payload.SiyiA8")

SiyiA8PayloadBackend::SiyiA8PayloadBackend(Vehicle* vehicle, NetworkPayloadDiscovery* discovery) : PayloadBackend(vehicle), _vehicle(vehicle)
{
    if (discovery) {
        _host = discovery->host();
        connect(discovery, &NetworkPayloadDiscovery::hostChanged, this, [this, discovery]() {
            _host = discovery->host();
            _setAvailable(false);
        });
        connect(discovery, &NetworkPayloadDiscovery::identified, this, &SiyiA8PayloadBackend::_identified);
        connect(discovery, &NetworkPayloadDiscovery::unavailable, this, [this]() { _setAvailable(false); });
    }
    _rateTimer.setInterval(500);
    connect(&_rateTimer, &QTimer::timeout, this, [this]() {
        if (isAvailable()) {
            _sendPacket(_ratePacket(_yawRate, _pitchRate));
        }
    });
}

bool SiyiA8PayloadBackend::isAvailable() const
{
    return _available;
}

bool SiyiA8PayloadBackend::supports(PayloadTypes::Feature feature) const
{
    switch (feature) {
        case PayloadTypes::Feature::Attitude:
        case PayloadTypes::Feature::AttitudeRate:
        case PayloadTypes::Feature::Center:
        case PayloadTypes::Feature::Photo:
        case PayloadTypes::Feature::VideoRecording:
            return true;
        default:
            return false;
    }
}

PayloadTypes::CommandResult SiyiA8PayloadBackend::setAttitude(double pitchDeg, double yawDeg)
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

PayloadTypes::CommandResult SiyiA8PayloadBackend::setRate(double pitchRateDegS, double yawRateDegS)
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

PayloadTypes::CommandResult SiyiA8PayloadBackend::center()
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

PayloadTypes::CommandResult SiyiA8PayloadBackend::onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag)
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

PayloadTypes::CommandResult SiyiA8PayloadBackend::toggleVideoRecording()
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    static const QByteArray packet = QByteArray::fromHex("55 66 01 01 00 00 00 0C 02 76 EE");
    return _sendPacket(packet) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

PayloadTypes::CommandResult SiyiA8PayloadBackend::takePhoto()
{
    if (!isAvailable()) {
        return PayloadTypes::CommandResult::NotConnected;
    }
    static const QByteArray packet = QByteArray::fromHex("55 66 01 01 00 00 00 0C 00 34 CE");
    return _sendPacket(packet) ? PayloadTypes::CommandResult::Accepted : PayloadTypes::CommandResult::ProtocolError;
}

double SiyiA8PayloadBackend::absoluteYaw() const
{
    return std::isfinite(_yawDeg) && _vehicle ? _yawDeg + _vehicle->heading()->rawValue().toDouble() : qQNaN();
}

void SiyiA8PayloadBackend::_identified(const QByteArray& hardwareIdPayload)
{
    const bool identified = _identifyHardwareId(hardwareIdPayload);
    qCInfo(SiyiA8PayloadLog) << "Identification result:" << identified << "hardwareId:" << hardwareIdPayload << "hex:" << hardwareIdPayload.toHex(' ');
    _setAvailable(identified);
}

void SiyiA8PayloadBackend::_setAvailable(bool available)
{
    if (_available == available) {
        return;
    }
    _available = available;
    if (!_available) {
        _rateTimer.stop();
        _pitchRate = 0.0;
        _yawRate = 0.0;
    }
    qCDebug(SiyiA8PayloadLog) << "available:" << available << "host:" << _host;
    emit availabilityChanged();
    emit stateChanged();
}

bool SiyiA8PayloadBackend::_sendPacket(const QByteArray& packet)
{
    const QHostAddress destination(_host);
    if (destination.isNull()) {
        qCWarning(SiyiA8PayloadLog) << "Invalid endpoint:" << _host;
        return false;
    }
    const qint64 bytesWritten = _socket.writeDatagram(packet, destination, _commandPort);
    if (bytesWritten != packet.size()) {
        qCWarning(SiyiA8PayloadLog) << "Datagram failed:" << _socket.errorString();
        return false;
    }
    qCDebug(SiyiA8PayloadLog) << "Sent:" << packet.toHex(' ') << "to" << destination.toString() << _commandPort;
    return true;
}

bool SiyiA8PayloadBackend::_identifyHardwareId(const QByteArray& hardwareIdPayload)
{
    static const QByteArray kA8HardwareId = QByteArray::fromHex("37 33 30 32 32 32 34 38 35 31");
    return hardwareIdPayload.startsWith(kA8HardwareId);
}

void SiyiA8PayloadBackend::_appendCrc(QByteArray& packet)
{
    quint16 crc = 0;
    for (const char byte : packet) {
        crc ^= static_cast<quint16>(static_cast<quint8>(byte)) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000) ? static_cast<quint16>((crc << 1) ^ 0x1021) : static_cast<quint16>(crc << 1);
        }
    }
    packet.append(static_cast<char>(crc & 0xFF));
    packet.append(static_cast<char>(crc >> 8));
}

QByteArray SiyiA8PayloadBackend::_attitudePacket(double yawDeg, double pitchDeg)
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
    _appendCrc(packet);
    return packet;
}

QByteArray SiyiA8PayloadBackend::_ratePacket(double yawRateDegS, double pitchRateDegS)
{
    static const auto toRateByte = [](double rate) {
        const int clamped = std::isfinite(rate) ? std::clamp(qRound(rate), -100, 100) : 0;
        return static_cast<char>(static_cast<qint8>(clamped));
    };
    QByteArray packet = QByteArray::fromHex("55 66 01 02 00 00 00 07");
    packet.append(toRateByte(yawRateDegS));
    packet.append(toRateByte(pitchRateDegS));
    _appendCrc(packet);
    return packet;
}
