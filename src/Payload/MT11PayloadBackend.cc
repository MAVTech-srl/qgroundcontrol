#include "MT11PayloadBackend.h"

#include "NetworkPayloadDiscovery.h"
#include "QGCLoggingCategory.h"
#include "Vehicle.h"

QGC_LOGGING_CATEGORY(Mt11PayloadLog, "Payload.Mt11")

MT11PayloadBackend::MT11PayloadBackend(Vehicle* vehicle, NetworkPayloadDiscovery* discovery) : PayloadBackend(vehicle)
{
    if (discovery) {
        _host = discovery->host();
        connect(discovery, &NetworkPayloadDiscovery::hostChanged, this, [this, discovery]() {
            _host = discovery->host();
            _setAvailable(false);
        });
        connect(discovery, &NetworkPayloadDiscovery::identified, this, &MT11PayloadBackend::_identified);
        connect(discovery, &NetworkPayloadDiscovery::unavailable, this, [this]() { _setAvailable(false); });
    }
}

bool MT11PayloadBackend::isAvailable() const
{
    return _available;
}

bool MT11PayloadBackend::supports(PayloadTypes::Feature feature) const
{
    Q_UNUSED(feature)
    return false;
}

void MT11PayloadBackend::_identified(const QByteArray& hardwareIdPayload)
{
    const bool identified = _identifyHardwareId(hardwareIdPayload);
    qCInfo(Mt11PayloadLog) << "Identification result:" << identified << "hardwareId:" << hardwareIdPayload << "hex:" << hardwareIdPayload.toHex(' ');
    _setAvailable(identified);
}

void MT11PayloadBackend::_setAvailable(bool available)
{
    if (_available == available) {
        return;
    }
    _available = available;
    qCDebug(Mt11PayloadLog) << "available:" << available << "host:" << _host;
    emit availabilityChanged();
    emit stateChanged();
}

bool MT11PayloadBackend::_identifyHardwareId(const QByteArray& hardwareIdPayload)
{
    static const QByteArray kMt11HardwareId = QByteArray::fromHex("38 41 30 32 32 32 37 37 37 35");
    return hardwareIdPayload.startsWith(kMt11HardwareId);
}
