#pragma once

#include <QtCore/QTimer>
#include <QtNetwork/QUdpSocket>

#include "PayloadBackend.h"

class Vehicle;
class NetworkPayloadDiscovery;

class SiyiA8PayloadBackend : public PayloadBackend
{
#ifdef QGC_UNITTEST_BUILD
    friend class PayloadTest;
#endif

public:
    explicit SiyiA8PayloadBackend(Vehicle* vehicle, NetworkPayloadDiscovery* discovery);

    QString id() const override { return QStringLiteral("SIYI Network"); }

    QString name() const override { return QStringLiteral("SIYI A8"); }

    bool isAvailable() const override;

    bool isNetwork() const override { return true; }

    bool supports(PayloadTypes::Feature feature) const override;

    PayloadTypes::CommandResult setAttitude(double pitchDeg, double yawDeg) override;
    PayloadTypes::CommandResult setRate(double pitchRateDegS, double yawRateDegS) override;
    PayloadTypes::CommandResult center() override;
    PayloadTypes::CommandResult setYawLock(bool lock) override;
    PayloadTypes::CommandResult onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag) override;
    PayloadTypes::CommandResult toggleVideoRecording() override;
    PayloadTypes::CommandResult takePhoto() override;

    double absolutePitch() const override { return _pitchDeg; }

    double bodyYaw() const override { return _yawDeg; }

    double absoluteYaw() const override;
    bool yawLock() const override { return _yawLock; }

private:
    void _identified(const QByteArray& hardwareIdPayload);
    static bool _identifyHardwareId(const QByteArray& hardwareIdPayload);
    void _setAvailable(bool available);
    bool _sendPacket(const QByteArray& packet);
    static QByteArray _attitudePacket(double yawDeg, double pitchDeg);
    static QByteArray _ratePacket(double yawRateDegS, double pitchRateDegS);

    Vehicle* _vehicle = nullptr;
    QTimer _rateTimer;
    QTimer _recordingStatusTimer;
    QUdpSocket _socket;
    QString _host;
    bool _available = false;
    double _pitchDeg = qQNaN();
    double _yawDeg = qQNaN();
    bool _yawLock = false;
    double _pitchRate = 0.0;
    double _yawRate = 0.0;

    static constexpr quint16 _commandPort = 37260;
};
