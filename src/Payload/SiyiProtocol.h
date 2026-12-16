#pragma once

class QByteArray;
class QHostAddress;
class QUdpSocket;
class PayloadBackend;

namespace SiyiProtocol {
void appendCrc(QByteArray& packet);
const QByteArray& recordingStatusRequest();
void readCaptureReplies(QUdpSocket& socket, const QHostAddress& host, PayloadBackend& backend);
}  // namespace SiyiProtocol
