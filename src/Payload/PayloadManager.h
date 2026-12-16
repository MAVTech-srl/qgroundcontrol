#pragma once

#include <QtCore/QObject>
#include <QtQmlIntegration/QtQmlIntegration>

#include "Payload.h"

class RadioJoystick;
class Vehicle;
class NetworkPayloadDiscovery;

class PayloadManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_MOC_INCLUDE("RadioJoystick.h")

    Q_PROPERTY(Payload* activePayload READ activePayload NOTIFY activePayloadChanged)
    Q_PROPERTY(Payload* payload READ payload CONSTANT)
    Q_PROPERTY(RadioJoystick* radioJoystick READ radioJoystick CONSTANT)

public:
    explicit PayloadManager(Vehicle* vehicle);
    ~PayloadManager() override;

    Payload* activePayload();

    Payload* payload() const { return _payload; }

    RadioJoystick* radioJoystick() const { return _radioJoystick; }

    void centerPayload();
    void setPayloadYawLock(bool lock);
    void payloadPitchStart(int direction);
    void payloadYawStart(int direction);
    void payloadPitchStop();
    void payloadYawStop();

signals:
    void activePayloadChanged();

private:
    void _refreshActivePayload();

    Vehicle* _vehicle = nullptr;
    NetworkPayloadDiscovery* _networkDiscovery = nullptr;
    Payload* _payload = nullptr;
    RadioJoystick* _radioJoystick = nullptr;
    double _pitchRate = 0.0;
    double _yawRate = 0.0;
};
