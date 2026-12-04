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

template <typename Mappings>
QVariantList serializedMappings(const Mappings& mappings)
{
    QVariantList values;
    for (const auto& action : mappings) {
        for (int binding : action) {
            values.append(binding);
        }
    }
    return values;
}

template <typename Mappings>
void loadMappings(Mappings& mappings, const QVariantList& values, int channelCount)
{
    qsizetype i = 0;
    for (auto& action : mappings) {
        for (int& binding : action) {
            binding = std::clamp(values.value(i++).toInt(), -channelCount, channelCount);
        }
    }
}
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
    _saveSettings();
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

QStringList RadioJoystick::buttonActionTitles() const
{
    return {tr("Gimbal Slew Up"),    tr("Gimbal Slew Down"),   tr("Gimbal Slew Left"),
            tr("Gimbal Slew Right"), tr("Gimbal Center Pitch+Yaw"), tr("Gimbal 90° Down")};
}

QVariantList RadioJoystick::axisMappings() const
{
    return serializedMappings(_axisMappings);
}

QVariantList RadioJoystick::buttonMappings() const
{
    return serializedMappings(_buttonMappings);
}

bool RadioJoystick::_setMapping(Bindings& bindings, int input, int channel, bool inverted)
{
    if (input < 0 || input >= _inputCount || channel < 0 || channel > _channelCount || _vehicle.armed()) {
        return false;
    }
    const int binding = inverted ? -channel : channel;
    if (bindings[input] == binding) {
        return false;
    }
    _stop();
    const int otherInput = 1 - input;
    if (std::abs(bindings[otherInput]) == channel) {
        bindings[otherInput] = 0;
    }
    bindings[input] = binding;
    _saveSettings();
    return true;
}

void RadioJoystick::setAxisMapping(int action, int input, int channel, bool reversed)
{
    if (action >= 0 && action < static_cast<int>(_axisMappings.size()) &&
        _setMapping(_axisMappings[action], input, channel, reversed)) {
        emit axisMappingsChanged();
    }
}

void RadioJoystick::setButtonMapping(int action, int input, int channel, bool activeLow)
{
    if (action >= 0 && action < ButtonActionCount && _setMapping(_buttonMappings[action], input, channel, activeLow)) {
        emit buttonMappingsChanged();
    }
}

void RadioJoystick::_loadSettings()
{
    QSettings settings;
    settings.beginGroup(_settingsGroup);
    _enabled = settings.value(QStringLiteral("enabled")).toBool();
    if (settings.contains(QStringLiteral("axisMappings"))) {
        loadMappings(_axisMappings, settings.value(QStringLiteral("axisMappings")).toList(), _channelCount);
    } else {
        const int pitch = std::clamp(settings.value(QStringLiteral("pitchChannel")).toInt(), 0, _channelCount);
        const int yaw = std::clamp(settings.value(QStringLiteral("yawChannel")).toInt(), 0, _channelCount);
        _axisMappings[Pitch][0] = settings.value(QStringLiteral("pitchReversed")).toBool() ? -pitch : pitch;
        _axisMappings[Yaw][0] = settings.value(QStringLiteral("yawReversed")).toBool() ? -yaw : yaw;
    }
    if (settings.contains(QStringLiteral("buttonMappings"))) {
        loadMappings(_buttonMappings, settings.value(QStringLiteral("buttonMappings")).toList(), _channelCount);
        return;
    }

    const QVariantList legacyActions = settings.value(QStringLiteral("buttonActions")).toList();
    const QVariantList legacyActiveLow = settings.value(QStringLiteral("buttonActiveLow")).toList();
    for (int channel = 1; channel <= _channelCount; ++channel) {
        // Old settings listed an action per channel, with zero meaning no action.
        const int legacyAction = legacyActions.value(channel - 1).toInt();
        if (legacyAction <= 0 || legacyAction > CenterPitchYaw + 1) {
            continue;
        }
        auto& bindings = _buttonMappings[legacyAction - 1];
        const auto freeInput = std::find(bindings.begin(), bindings.end(), 0);
        if (freeInput != bindings.end()) {
            *freeInput = legacyActiveLow.value(channel - 1).toBool() ? -channel : channel;
        }
    }
}

void RadioJoystick::_saveSettings() const
{
    QSettings settings;
    settings.beginGroup(_settingsGroup);
    settings.setValue(QStringLiteral("enabled"), _enabled);
    settings.setValue(QStringLiteral("axisMappings"), axisMappings());
    settings.setValue(QStringLiteral("buttonMappings"), buttonMappings());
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
    if (!_enabled || !_payload.available()) {
        return;
    }
    for (const auto& bindings : _axisMappings) {
        for (int binding : bindings) {
            if (!_channelValid(std::abs(binding))) {
                _stop();
                return;
            }
        }
    }

    std::array<bool, ButtonActionCount> held{};
    std::array<bool, ButtonActionCount> justPressed{};
    for (int action = 0; action < ButtonActionCount; ++action) {
        bool wasHeld = false;
        for (int input = 0; input < _inputCount; ++input) {
            const int binding = _buttonMappings[action][input];
            if (binding == 0) {
                continue;
            }
            const int channel = std::abs(binding);
            if (!_channelValid(channel)) {
                _stop();
                return;
            }
            const int offset = _channelValues.at(channel - 1) - kCenter;
            bool& pressed = _pressed[action][input];
            const int threshold = pressed ? kButtonReleaseThreshold : kButtonThreshold;
            wasHeld |= pressed;
            pressed = (binding < 0 ? -offset : offset) >= threshold;
            held[action] |= pressed;
        }
        justPressed[action] = held[action] && !wasHeld;
    }
    const double pitch = _axisValue(_axisMappings[Pitch]);
    const double yaw = _axisValue(_axisMappings[Yaw]);
    if (_waitingForNeutral) {
        _waitingForNeutral =
            pitch != 0.0 || yaw != 0.0 || std::any_of(held.cbegin(), held.cend(), [](bool down) { return down; });
        return;
    }
    if (held[CenterPitchYaw] || held[LookDown]) {
        _stop();
        if (held[CenterPitchYaw] != held[LookDown]) {
            if (justPressed[CenterPitchYaw]) {
                _payload.center();
            } else if (justPressed[LookDown] && _payload.supportsAttitude()) {
                _payload.setAttitude(-90.0, 0.0);
            }
        }
        return;
    }
    if (!_payload.supportsRate()) {
        return;
    }

    const double speed =
        SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();
    const bool up = held[PitchUp];
    const bool down = held[PitchDown];
    const bool left = held[YawLeft];
    const bool right = held[YawRight];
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
    _pressed = {};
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

double RadioJoystick::_axisValue(int binding) const
{
    if (binding == 0) {
        return 0.0;
    }
    const int offset = _channelValues.at(std::abs(binding) - 1) - kCenter;
    const double magnitude =
        std::clamp((std::abs(offset) - kAxisDeadband) / double(kAxisTravel - kAxisDeadband), 0.0, 1.0);
    return ((offset < 0) != (binding < 0)) ? -magnitude : magnitude;
}

double RadioJoystick::_axisValue(const Bindings& bindings) const
{
    const double primary = _axisValue(bindings[0]);
    const double secondary = _axisValue(bindings[1]);
    return std::abs(primary) >= std::abs(secondary) ? primary : secondary;
}
