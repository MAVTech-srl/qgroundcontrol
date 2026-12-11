#pragma once

#include <QtCore/QTimer>
#include <QtNetwork/QUdpSocket>

#include "PayloadBackend.h"

class NetworkPayloadDiscovery : public QObject
{
    Q_OBJECT
#ifdef QGC_UNITTEST_BUILD
    friend class PayloadTest;
#endif

public:
    explicit NetworkPayloadDiscovery(QObject* parent = nullptr);

    QString host() const { return _host; }

signals:
    void identified(const QByteArray& hardwareIdPayload);
    void unavailable();
    void hostChanged();

private slots:
    void _rtspUrlChanged();
    void _sendIdentificationRequest();
    void _readIdentificationResponse();

private:
    void _updateHost();
    static bool _validResponse(const QByteArray& packet, QByteArray& payload);
    static void _appendCrc(QByteArray& packet);
    static QByteArray _hardwareIdRequestPacket();

    QTimer _identificationTimer;
    QUdpSocket _socket;
    QString _host;

    static constexpr quint16 _commandPort = 37260;
};
