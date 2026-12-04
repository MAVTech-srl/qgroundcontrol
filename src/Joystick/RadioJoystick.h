#pragma once

#include <QtCore/QObject>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>
#include <array>

class Payload;
class Vehicle;

/// A QGC joystick backed by the vehicle's RC telemetry, with gimbal outputs only.
class RadioJoystick : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool inputAvailable READ inputAvailable NOTIFY channelValuesChanged)
    Q_PROPERTY(QList<int> channelValues READ channelValues NOTIFY channelValuesChanged)
    Q_PROPERTY(QStringList channelLabels READ channelLabels CONSTANT)
    Q_PROPERTY(QStringList buttonActionTitles READ buttonActionTitles CONSTANT)
    Q_PROPERTY(QVariantList axisMappings READ axisMappings NOTIFY axisMappingsChanged)
    Q_PROPERTY(QVariantList buttonMappings READ buttonMappings NOTIFY buttonMappingsChanged)

public:
    RadioJoystick(Vehicle& vehicle, Payload& payload, QObject* parent);

    bool enabled() const { return _enabled; }

    void setEnabled(bool enabled);

    bool inputAvailable() const { return !_channelValues.isEmpty(); }

    QList<int> channelValues() const { return _channelValues; }

    QStringList channelLabels() const;

    enum Axis
    {
        Pitch,
        Yaw
    };

    enum ButtonAction
    {
        PitchUp,
        PitchDown,
        YawLeft,
        YawRight,
        CenterPitchYaw,
        LookDown,
        ButtonActionCount
    };

    QStringList buttonActionTitles() const;
    QVariantList axisMappings() const;
    QVariantList buttonMappings() const;

    Q_INVOKABLE void setAxisMapping(int action, int input, int channel, bool reversed);
    Q_INVOKABLE void setButtonMapping(int action, int input, int channel, bool activeLow);

signals:
    void enabledChanged();
    void channelValuesChanged();
    void buttonMappingsChanged();
    void axisMappingsChanged();

private:
    static constexpr int _channelCount = 18;
    static constexpr int _inputCount = 2;
    // A negative channel number reverses an axis or makes a button active low.
    using Bindings = std::array<int, _inputCount>;

    void _loadSettings();
    void _saveSettings() const;
    bool _setMapping(Bindings& bindings, int input, int channel, bool inverted);
    void _channelsReceived(const QList<int>& values);
    void _checkReceiver();
    bool _receiverHealthy() const;
    void _clearInput();
    void _stop();
    bool _channelValid(int channel) const;
    double _axisValue(int binding) const;
    double _axisValue(const Bindings& bindings) const;

    Vehicle& _vehicle;
    Payload& _payload;
    QString _settingsGroup;
    QList<int> _channelValues;
    QTimer _inputTimeout;
    std::array<Bindings, 2> _axisMappings{};
    std::array<Bindings, ButtonActionCount> _buttonMappings{};
    std::array<std::array<bool, _inputCount>, ButtonActionCount> _pressed{};
    bool _enabled = false;
    bool _waitingForNeutral = true;
    double _pitchRate = 0.0;
    double _yawRate = 0.0;
};
