#pragma once

#include <QtCore/QObject>
#include <QtQmlIntegration/QtQmlIntegration>

#include "Payload.h"

class Vehicle;

class PayloadManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(Payload* activePayload READ activePayload NOTIFY activePayloadChanged)
    Q_PROPERTY(Payload* payload READ payload CONSTANT)

public:
    explicit PayloadManager(Vehicle* vehicle);
    ~PayloadManager() override;

    Payload* activePayload();

    Payload* payload() const { return _payload; }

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
    Payload* _payload = nullptr;
    double _pitchRate = 0.0;
    double _yawRate = 0.0;
};
