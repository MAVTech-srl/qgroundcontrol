#include "PayloadManager.h"

#include "GimbalControllerSettings.h"
#include "MavlinkPayloadBackend.h"
#include "QGCLoggingCategory.h"
#include "SettingsManager.h"
#include "SiyiA8PayloadBackend.h"
#include "Vehicle.h"

QGC_LOGGING_CATEGORY(PayloadManagerLog, "Payload.PayloadManager")

PayloadManager::PayloadManager(Vehicle* vehicle) : QObject(vehicle), _vehicle(vehicle), _payload(new Payload(this))
{
    qCDebug(PayloadManagerLog) << this;
    _payload->addBackend(new MavlinkPayloadBackend(_vehicle));
    _payload->addBackend(new SiyiA8PayloadBackend(_vehicle));
    connect(_payload, &Payload::availableChanged, this, &PayloadManager::_refreshActivePayload);
}

PayloadManager::~PayloadManager()
{
    qCDebug(PayloadManagerLog) << this;
}

Payload* PayloadManager::activePayload()
{
    return _payload->available() ? _payload : nullptr;
}

void PayloadManager::_refreshActivePayload()
{
    emit activePayloadChanged();
}

void PayloadManager::centerPayload()
{
    if (Payload* active = activePayload()) {
        active->center();
    }
}

void PayloadManager::setPayloadYawLock(bool lock)
{
    if (Payload* active = activePayload()) {
        active->setYawLock(lock);
    }
}

void PayloadManager::payloadPitchStart(int direction)
{
    _pitchRate = direction * SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();
    if (Payload* active = activePayload()) {
        active->setRate(_pitchRate, _yawRate);
    }
}

void PayloadManager::payloadYawStart(int direction)
{
    _yawRate = direction * SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();
    if (Payload* active = activePayload()) {
        active->setRate(_pitchRate, _yawRate);
    }
}

void PayloadManager::payloadPitchStop()
{
    _pitchRate = 0.0;
    if (Payload* active = activePayload()) {
        active->setRate(0.0, _yawRate);
    }
}

void PayloadManager::payloadYawStop()
{
    _yawRate = 0.0;
    if (Payload* active = activePayload()) {
        active->setRate(_pitchRate, 0.0);
    }
}
