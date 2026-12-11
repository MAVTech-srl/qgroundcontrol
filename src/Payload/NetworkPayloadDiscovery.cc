#include "NetworkPayloadDiscovery.h"

#include <QtCore/QUrl>
#include <QtNetwork/QHostAddress>

#include "Fact.h"
#include "QGCLoggingCategory.h"
#include "SettingsManager.h"
#include "VideoSettings.h"

QGC_LOGGING_CATEGORY(NetworkPayloadDiscoveryLog, "Payload.NetworkDiscovery")

NetworkPayloadDiscovery::NetworkPayloadDiscovery(QObject* parent) : QObject(parent)
{
    VideoSettings* const videoSettings = SettingsManager::instance()->videoSettings();
    connect(videoSettings->rtspUrl(), &Fact::rawValueChanged, this, &NetworkPayloadDiscovery::_rtspUrlChanged);

    _identificationTimer.setInterval(1000);
    connect(&_identificationTimer, &QTimer::timeout, this, &NetworkPayloadDiscovery::_sendIdentificationRequest);
    connect(&_socket, &QUdpSocket::readyRead, this, &NetworkPayloadDiscovery::_readIdentificationResponse);

    if (!_socket.bind(QHostAddress::AnyIPv4, 0)) {
        qCWarning(NetworkPayloadDiscoveryLog) << "Could not bind discovery socket:" << _socket.errorString();
    } else {
        qCInfo(NetworkPayloadDiscoveryLog) << "Discovery socket bound to local port:" << _socket.localPort();
    }
    _updateHost();
}

void NetworkPayloadDiscovery::_rtspUrlChanged()
{
    _updateHost();
}

void NetworkPayloadDiscovery::_updateHost()
{
    const QString newHost = QUrl(SettingsManager::instance()->videoSettings()->rtspUrl()->rawValue().toString()).host();
    if (_host == newHost) {
        return;
    }
    qCInfo(NetworkPayloadDiscoveryLog) << "RTSP host changed from:" << _host << "to:" << newHost;
    _host = newHost;
    _identificationTimer.stop();
    emit hostChanged();
    emit unavailable();
    if (_host.isEmpty()) {
        _identificationTimer.stop();
        return;
    }
    _sendIdentificationRequest();
    _identificationTimer.start();
}

void NetworkPayloadDiscovery::_sendIdentificationRequest()
{
    const QHostAddress destination(_host);
    if (destination.isNull()) {
        qCDebug(NetworkPayloadDiscoveryLog) << "Invalid or unresolved host:" << _host;
        return;
    }
    const QByteArray request = _hardwareIdRequestPacket();
    if (_socket.writeDatagram(request, destination, _commandPort) != request.size()) {
        qCWarning(NetworkPayloadDiscoveryLog) << "Hardware ID request failed:" << _socket.errorString();
    } else {
        qCInfo(NetworkPayloadDiscoveryLog)
            << "Sent hardware ID request:" << request.toHex(' ') << "to" << destination.toString() << _commandPort;
    }
}

void NetworkPayloadDiscovery::_readIdentificationResponse()
{
    const QHostAddress expectedSender(_host);
    while (_socket.hasPendingDatagrams()) {
        QByteArray packet(static_cast<qsizetype>(_socket.pendingDatagramSize()), Qt::Uninitialized);
        QHostAddress sender;
        quint16 senderPort = 0;
        _socket.readDatagram(packet.data(), packet.size(), &sender, &senderPort);
        if ((expectedSender.isNull()) || (sender != expectedSender)) {
            continue;
        }

        QByteArray payload;
        if (!_validResponse(packet, payload)) {
            qCInfo(NetworkPayloadDiscoveryLog) << "Ignored non-identification response from:" << sender.toString() << "port:" << senderPort << "packet:" << packet.toHex(' ');
            continue;
        }

        qCDebug(NetworkPayloadDiscoveryLog) << "Hardware ID response from:" << sender.toString() << "port:" << senderPort << "payload:" << payload.toHex(' ');
        _identificationTimer.stop();
        qCInfo(NetworkPayloadDiscoveryLog) << "Locked hardware identity until RTSP host changes";
        emit identified(payload);
        qCInfo(NetworkPayloadDiscoveryLog) << "Hardware ID identified:" << payload << "hex:" << payload.toHex(' ');
        return;
    }
}

bool NetworkPayloadDiscovery::_validResponse(const QByteArray& packet, QByteArray& payload)
{
    constexpr qsizetype kPayloadOffset = 8;
    constexpr qsizetype kHardwareIdSize = 10;
    if ((packet.size() != (kPayloadOffset + kHardwareIdSize + 4)) || (static_cast<quint8>(packet[0]) != 0x55) ||
        (static_cast<quint8>(packet[1]) != 0x66) || (static_cast<quint8>(packet[2]) != 0x02) ||
        (static_cast<quint8>(packet[3]) != 0x0C)) {
        return false;
    }
    QByteArray checksumInput = packet.left(packet.size() - 2);
    _appendCrc(checksumInput);
    if (checksumInput != packet) {
        return false;
    }
    payload = packet.mid(kPayloadOffset, kHardwareIdSize);
    return true;
}

void NetworkPayloadDiscovery::_appendCrc(QByteArray& packet)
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

QByteArray NetworkPayloadDiscovery::_hardwareIdRequestPacket()
{
    return QByteArray::fromHex("55 66 01 00 00 00 00 02 07 F4");
}
