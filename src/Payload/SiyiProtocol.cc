#include "SiyiProtocol.h"

#include <QtCore/QCoreApplication>
#include <QtNetwork/QNetworkDatagram>
#include <QtNetwork/QUdpSocket>

#include "AppMessages.h"
#include "PayloadBackend.h"

void SiyiProtocol::appendCrc(QByteArray& packet)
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

const QByteArray& SiyiProtocol::recordingStatusRequest()
{
    static const QByteArray packet = [] {
        QByteArray request = QByteArray::fromHex("55 66 01 00 00 00 00 0A");
        appendCrc(request);
        return request;
    }();
    return packet;
}

void SiyiProtocol::readCaptureReplies(QUdpSocket& socket, const QHostAddress& host, PayloadBackend& backend)
{
    static const QByteArray replyHeader = QByteArray::fromHex("55 66 02");
    while (socket.hasPendingDatagrams()) {
        const QNetworkDatagram datagram = socket.receiveDatagram();
        if (host.isNull() || !datagram.senderAddress().isEqual(host, QHostAddress::ConvertV4MappedToIPv4)) {
            continue;
        }

        const QByteArray packet = datagram.data();
        if (packet.size() < 11 || !packet.startsWith(replyHeader)) {
            continue;
        }
        const qsizetype replySize = static_cast<quint8>(packet[3]) + (static_cast<quint8>(packet[4]) << 8);
        const bool systemInfo = packet[7] == 0x0A && replySize >= 4;
        const bool captureFeedback = packet[7] == 0x0B && replySize == 1;
        if (packet.size() != replySize + 10) {
            continue;
        }
        QByteArray verifiedPacket = packet.chopped(2);
        appendCrc(verifiedPacket);
        if (verifiedPacket != packet) {
            continue;
        }

        backend.handleProtocolReply(static_cast<quint8>(packet[7]), packet.mid(8, replySize));
        if (!systemInfo && !captureFeedback) {
            continue;
        }

        if (systemInfo) {
            // The fourth byte of the system information payload is the recording status.
            const auto recordingStatus = static_cast<quint8>(packet[11]);
            if (recordingStatus <= 3) {
                backend.reportRecording(recordingStatus == 1);
            }
            continue;
        }

        switch (packet[8]) {
            case 0x00:
                backend.reportPhotoCaptured();
                break;
            case 0x01:
                QGC::showCriticalVehicleMessage(
                    QCoreApplication::translate("SiyiProtocol", "%1 could not take a photo. Check SD Card.").arg(backend.name()));
                break;
            case 0x04:
                QGC::showCriticalVehicleMessage(
                    QCoreApplication::translate("SiyiProtocol", "%1 video recording command failed. Check SD Card.").arg(backend.name()));
                break;
            case 0x05:
                backend.reportRecording(true);
                break;
            case 0x06:
                backend.reportRecording(false);
                break;
        }
    }
}
