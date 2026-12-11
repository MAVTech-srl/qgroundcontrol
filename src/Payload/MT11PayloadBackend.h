#pragma once

#include "PayloadBackend.h"

class Vehicle;
class NetworkPayloadDiscovery;

class MT11PayloadBackend : public PayloadBackend
{
#ifdef QGC_UNITTEST_BUILD
    friend class PayloadTest;
#endif

public:
    explicit MT11PayloadBackend(Vehicle* vehicle, NetworkPayloadDiscovery* discovery);

    QString id() const override { return QStringLiteral("MT11 Network"); }

    QString name() const override { return QStringLiteral("MT11"); }

    bool isAvailable() const override;

    bool isNetwork() const override { return true; }

    bool supports(PayloadTypes::Feature feature) const override;

private:
    void _identified(const QByteArray& hardwareIdPayload);
    static bool _identifyHardwareId(const QByteArray& hardwareIdPayload);
    void _setAvailable(bool available);

    QString _host;
    bool _available = false;
};
