#pragma once

#include <QtCore/QProcess>
#include <QtCore/QTimer>
#include <QtNetwork/QUdpSocket>

#include "PayloadBackend.h"

class Vehicle;

class SiyiA8PayloadBackend : public PayloadBackend
{
#ifdef QGC_UNITTEST_BUILD
    friend class PayloadTest;
#endif

public:
    explicit SiyiA8PayloadBackend(Vehicle* vehicle);

    QString id() const override { return QStringLiteral("SIYI Network"); }

    QString name() const override { return QStringLiteral("SIYI A8"); }

    bool isAvailable() const override;

    bool isNetwork() const override { return true; }

    bool supports(PayloadTypes::Feature feature) const override;

    PayloadTypes::CommandResult setAttitude(double pitchDeg, double yawDeg) override;
    PayloadTypes::CommandResult setRate(double pitchRateDegS, double yawRateDegS) override;
    PayloadTypes::CommandResult center() override;
    PayloadTypes::CommandResult onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag) override;
    PayloadTypes::CommandResult toggleVideoRecording() override;
    PayloadTypes::CommandResult takePhoto() override;

    double absolutePitch() const override { return _pitchDeg; }

    double bodyYaw() const override { return _yawDeg; }

    double absoluteYaw() const override;

private:
    void _rtspUrlChanged();
    void _updateHost();
    void _startPing();
    void _pingFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void _setAvailable(bool available);
    bool _sendPacket(const QByteArray& packet);
    static void _appendCrc(QByteArray& packet);
    static QByteArray _attitudePacket(double yawDeg, double pitchDeg);
    static QByteArray _ratePacket(double yawRateDegS, double pitchRateDegS);

    Vehicle* _vehicle = nullptr;
    QTimer _pingTimer;
    QTimer _rateTimer;
    QProcess _pingProcess;
    QUdpSocket _socket;
    QString _host;
    QString _pingHost;
    unsigned _pingFailures = 0;
    bool _pingUnavailableLogged = false;
    bool _available = false;
    double _pitchDeg = qQNaN();
    double _yawDeg = qQNaN();
    double _pitchRate = 0.0;
    double _yawRate = 0.0;

    static constexpr quint16 _commandPort = 37260;
};
