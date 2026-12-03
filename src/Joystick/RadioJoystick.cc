#include "RadioJoystick.h"

#include <QtCore/QSettings>
#include <algorithm>
#include <cstdlib>

#include "GimbalControllerSettings.h"
#include "MultiVehicleManager.h"
#include "Payload.h"
#include "SettingsManager.h"
#include "Vehicle.h"
#include "VehicleLinkManager.h"

namespace {
constexpr int kInputTimeoutMs = 1500;
constexpr int kCenter = 1500;
constexpr int kAxisDeadband = 50;
constexpr int kAxisTravel = 500;
constexpr int kButtonThreshold = 200;
constexpr int kButtonReleaseThreshold = 125;
}  // namespace

RadioJoystick::RadioJoystick(Vehicle& vehicle, Payload& payload, QObject* parent)
    : QObject(parent),
      _vehicle(vehicle),
      _payload(payload),
      _settingsGroup(QStringLiteral("RadioJoystick/%1").arg(vehicle.id()))
{
    _loadSettings();
    _inputTimeout.setInterval(kInputTimeoutMs);
    _inputTimeout.setSingleShot(true);
    connect(&_inputTimeout, &QTimer::timeout, this, &RadioJoystick::_clearInput);
    connect(&vehicle, &Vehicle::rcChannelsRawChanged, this, &RadioJoystick::_channelsReceived);
    connect(&vehicle, &Vehicle::sensorsHealthBitsChanged, this, &RadioJoystick::_checkReceiver);
    connect(&vehicle, &Vehicle::sensorsEnabledBitsChanged, this, &RadioJoystick::_checkReceiver);
    connect(&vehicle, &Vehicle::sensorsPresentBitsChanged, this, &RadioJoystick::_checkReceiver);
    if (VehicleLinkManager* links = vehicle.vehicleLinkManager()) {
        connect(links, &VehicleLinkManager::communicationLostChanged, this, [this](bool lost) {
            if (lost) {
                _clearInput();
            }
        });
    }
    connect(&payload, &Payload::availableChanged, this, &RadioJoystick::_stop);
    connect(MultiVehicleManager::instance(), &MultiVehicleManager::activeVehicleChanged, this, [this](Vehicle* active) {
        if (active != &_vehicle) {
            setEnabled(false);
            _clearInput();
        }
    });
}

void RadioJoystick::setEnabled(bool enabled)
{
    if (enabled == _enabled || (enabled && (!inputAvailable() || _vehicle.armed()))) {
        return;
    }
    _stop();
    _enabled = enabled;
    emit enabledChanged();
}

QStringList RadioJoystick::channelLabels() const
{
    QStringList labels;
    for (int channel = 1; channel <= _channelCount; ++channel) {
        labels.append(tr("CH %1").arg(channel));
    }
    return labels;
}

QStringList RadioJoystick::assignableActionTitles() const
{
    return {buttonActionNone(), tr("Gimbal Up"),    tr("Gimbal Down"),
            tr("Gimbal Left"),  tr("Gimbal Right"), tr("Gimbal Center")};
}

QStringList RadioJoystick::buttonActions() const
{
    const QStringList titles = assignableActionTitles();
    QStringList actions;
    for (ButtonAction action : _buttonActions) {
        actions.append(titles.at(static_cast<int>(action)));
    }
    return actions;
}

void RadioJoystick::setButtonAction(int button, const QString& title)
{
    const qsizetype actionIndex = assignableActionTitles().indexOf(title);
    if (button < 0 || button >= _channelCount || actionIndex < 0 || _vehicle.armed()) {
        return;
    }
    const auto action = static_cast<ButtonAction>(actionIndex);
    if (_buttonActions[button] == action) {
        return;
    }
    _stop();
    _buttonActions[button] = action;
    _saveSettings();
    emit buttonActionsChanged();
}

bool RadioJoystick::buttonActiveLow(int button) const
{
    return button >= 0 && button < _channelCount && _buttonActiveLow[button];
}

void RadioJoystick::setButtonActiveLow(int button, bool activeLow)
{
    if (button < 0 || button >= _channelCount || _buttonActiveLow[button] == activeLow || _vehicle.armed()) {
        return;
    }
    _stop();
    _buttonActiveLow[button] = activeLow;
    _saveSettings();
    emit buttonActionsChanged();
}

void RadioJoystick::setAxisMapping(bool pitch, int channel, bool reversed)
{
    if (channel < 0 || channel > _channelCount || _vehicle.armed()) {
        return;
    }
    int& mappedChannel = pitch ? _pitchChannel : _yawChannel;
    bool& mappedReverse = pitch ? _pitchReversed : _yawReversed;
    if (mappedChannel == channel && mappedReverse == reversed) {
        return;
    }
    _stop();
    mappedChannel = channel;
    mappedReverse = reversed;
    _saveSettings();
    emit axisMappingsChanged();
}

void RadioJoystick::_loadSettings()
{
    QSettings settings;
    settings.beginGroup(_settingsGroup);
    _pitchChannel = std::clamp(settings.value(QStringLiteral("pitchChannel")).toInt(), 0, _channelCount);
    _yawChannel = std::clamp(settings.value(QStringLiteral("yawChannel")).toInt(), 0, _channelCount);
    _pitchReversed = settings.value(QStringLiteral("pitchReversed")).toBool();
    _yawReversed = settings.value(QStringLiteral("yawReversed")).toBool();
    const QVariantList actions = settings.value(QStringLiteral("buttonActions")).toList();
    const QVariantList activeLow = settings.value(QStringLiteral("buttonActiveLow")).toList();
    for (int button = 0; button < _channelCount; ++button) {
        const int action = actions.value(button).toInt();
        if (action >= 0 && action < static_cast<int>(ButtonAction::Count)) {
            _buttonActions[button] = static_cast<ButtonAction>(action);
        }
        _buttonActiveLow[button] = activeLow.value(button).toBool();
    }
}

void RadioJoystick::_saveSettings() const
{
    QSettings settings;
    settings.beginGroup(_settingsGroup);
    settings.setValue(QStringLiteral("pitchChannel"), _pitchChannel);
    settings.setValue(QStringLiteral("yawChannel"), _yawChannel);
    settings.setValue(QStringLiteral("pitchReversed"), _pitchReversed);
    settings.setValue(QStringLiteral("yawReversed"), _yawReversed);
    QVariantList actions;
    QVariantList activeLow;
    for (int button = 0; button < _channelCount; ++button) {
        actions.append(static_cast<int>(_buttonActions[button]));
        activeLow.append(_buttonActiveLow[button]);
    }
    settings.setValue(QStringLiteral("buttonActions"), actions);
    settings.setValue(QStringLiteral("buttonActiveLow"), activeLow);
}

void RadioJoystick::_channelsReceived(const QList<int>& values)
{
    if (MultiVehicleManager::instance()->activeVehicle() != &_vehicle) {
        return;
    }
    const VehicleLinkManager* links = _vehicle.vehicleLinkManager();
    if (values.isEmpty() || (links && links->communicationLost()) || !_receiverHealthy()) {
        _clearInput();
        return;
    }
    _inputTimeout.start();
    if (_channelValues != values) {
        _channelValues = values;
        emit channelValuesChanged();
    }
    if (!_enabled || !_payload.supportsRate()) {
        return;
    }
    if (!_channelValid(_pitchChannel) || !_channelValid(_yawChannel)) {
        _stop();
        return;
    }

    std::array<bool, static_cast<int>(ButtonAction::Count)> held{};
    bool centerPressed = false;
    for (int button = 0; button < _channelCount; ++button) {
        const ButtonAction action = _buttonActions[button];
        if (action == ButtonAction::None) {
            continue;
        }
        if (!_channelValid(button + 1)) {
            _stop();
            return;
        }
        const int offset = _channelValues.at(button) - kCenter;
        const int threshold = _pressed[button] ? kButtonReleaseThreshold : kButtonThreshold;
        const bool pressed = (_buttonActiveLow[button] ? -offset : offset) >= threshold;
        centerPressed |= action == ButtonAction::Center && pressed && !_pressed[button];
        _pressed[button] = pressed;
        held[static_cast<int>(action)] |= pressed;
    }
    const auto isHeld = [&held](ButtonAction action) { return held[static_cast<int>(action)]; };
    const double pitch = _axisValue(_pitchChannel, _pitchReversed);
    const double yaw = _axisValue(_yawChannel, _yawReversed);
    if (_waitingForNeutral) {
        _waitingForNeutral =
            pitch != 0.0 || yaw != 0.0 || std::any_of(held.cbegin(), held.cend(), [](bool down) { return down; });
        return;
    }
    if (isHeld(ButtonAction::Center)) {
        if (centerPressed) {
            _stop();
            _payload.center();
        }
        return;
    }

    const double speed =
        SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();
    const bool up = isHeld(ButtonAction::PitchUp);
    const bool down = isHeld(ButtonAction::PitchDown);
    const bool left = isHeld(ButtonAction::YawLeft);
    const bool right = isHeld(ButtonAction::YawRight);
    const double pitchRate = speed * ((up || down) ? up - down : pitch);
    const double yawRate = speed * ((left || right) ? right - left : yaw);
    if (pitchRate != _pitchRate || yawRate != _yawRate) {
        _pitchRate = pitchRate;
        _yawRate = yawRate;
        if (_payload.setRate(pitchRate, yawRate) != static_cast<int>(PayloadTypes::CommandResult::Accepted)) {
            _stop();
        }
    }
}

bool RadioJoystick::_receiverHealthy() const
{
    constexpr int rc = MAV_SYS_STATUS_SENSOR_RC_RECEIVER;
    const int monitored = _vehicle.sensorsPresentBits() & _vehicle.sensorsEnabledBits();
    return !(monitored & rc) || (_vehicle.sensorsHealthBits() & rc);
}

void RadioJoystick::_checkReceiver()
{
    if (!_receiverHealthy()) {
        _clearInput();
    }
}

void RadioJoystick::_clearInput()
{
    _inputTimeout.stop();
    _stop();
    if (!_channelValues.isEmpty()) {
        _channelValues.clear();
        emit channelValuesChanged();
    }
}

void RadioJoystick::_stop()
{
    _waitingForNeutral = true;
    _pressed.fill(false);
    if (_pitchRate != 0.0 || _yawRate != 0.0) {
        _pitchRate = 0.0;
        _yawRate = 0.0;
        _payload.setRate(0.0, 0.0);
    }
}

bool RadioJoystick::_channelValid(int channel) const
{
    if (channel == 0) {
        return true;
    }
    const int value = _channelValues.value(channel - 1);
    return value >= 800 && value <= 2200;
}

double RadioJoystick::_axisValue(int channel, bool reversed) const
{
    if (channel == 0) {
        return 0.0;
    }
    const int offset = _channelValues.at(channel - 1) - kCenter;
    const double magnitude =
        std::clamp((std::abs(offset) - kAxisDeadband) / double(kAxisTravel - kAxisDeadband), 0.0, 1.0);
    return ((offset < 0) != reversed) ? -magnitude : magnitude;
}
