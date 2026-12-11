#include "PayloadManager.h"

#include "GimbalControllerSettings.h"
#include "MT11PayloadBackend.h"
#include "MavlinkPayloadBackend.h"
#include "NetworkPayloadDiscovery.h"
#include "QGCLoggingCategory.h"
#include "RadioJoystick.h"
#include "SettingsManager.h"
#include "SiyiA8PayloadBackend.h"
#include "Vehicle.h"

QGC_LOGGING_CATEGORY(PayloadManagerLog, "Payload.PayloadManager")

PayloadManager::PayloadManager(Vehicle* vehicle) : QObject(vehicle), _vehicle(vehicle), _payload(new Payload(this))
{
    qCDebug(PayloadManagerLog) << this;
    _networkDiscovery = new NetworkPayloadDiscovery(this);
    _payload->addBackend(new MavlinkPayloadBackend(_vehicle));
    _payload->addBackend(new SiyiA8PayloadBackend(_vehicle, _networkDiscovery));
    _payload->addBackend(new MT11PayloadBackend(_vehicle, _networkDiscovery));
    connect(_payload, &Payload::availableChanged, this, &PayloadManager::_refreshActivePayload);
    if (_vehicle) {
        _radioJoystick = new RadioJoystick(*_vehicle, *_payload, this);
        connect(_radioJoystick, &RadioJoystick::enabledChanged, this, [this]() {
            if (_radioJoystick->enabled() && (_pitchRate != 0.0 || _yawRate != 0.0)) {
                _pitchRate = 0.0;
                _yawRate = 0.0;
                _payload->setRate(0.0, 0.0);
            }
        });
    }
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
    qCInfo(PayloadManagerLog) << "Payload availability changed:"
                              << "available:" << _payload->available()
                              << "isNetwork:" << _payload->isNetwork()
                              << "name:" << _payload->name()
                              << "transport:" << _payload->activeTransport();
    emit activePayloadChanged();
}

void PayloadManager::centerPayload()
{
    if (_radioJoystick && _radioJoystick->enabled()) {
        return;
    }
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
    if (_radioJoystick && _radioJoystick->enabled()) {
        return;
    }
    _pitchRate = direction * SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();
    if (Payload* active = activePayload()) {
        active->setRate(_pitchRate, _yawRate);
    }
}

void PayloadManager::payloadYawStart(int direction)
{
    if (_radioJoystick && _radioJoystick->enabled()) {
        return;
    }
    _yawRate = direction * SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();
    if (Payload* active = activePayload()) {
        active->setRate(_pitchRate, _yawRate);
    }
}

void PayloadManager::payloadPitchStop()
{
    if (_radioJoystick && _radioJoystick->enabled()) {
        return;
    }
    _pitchRate = 0.0;
    if (Payload* active = activePayload()) {
        active->setRate(0.0, _yawRate);
    }
}

void PayloadManager::payloadYawStop()
{
    if (_radioJoystick && _radioJoystick->enabled()) {
        return;
    }
    _yawRate = 0.0;
    if (Payload* active = activePayload()) {
        active->setRate(_pitchRate, 0.0);
    }
}
