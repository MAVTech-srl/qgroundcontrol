#pragma once

#include <QtCore/QObject>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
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
    Q_PROPERTY(int buttonCount READ buttonCount CONSTANT)
    Q_PROPERTY(QStringList buttonActions READ buttonActions NOTIFY buttonActionsChanged)
    Q_PROPERTY(QStringList assignableActionTitles READ assignableActionTitles CONSTANT)
    Q_PROPERTY(QString buttonActionNone READ buttonActionNone CONSTANT)
    Q_PROPERTY(int pitchChannel READ pitchChannel NOTIFY axisMappingsChanged)
    Q_PROPERTY(int yawChannel READ yawChannel NOTIFY axisMappingsChanged)
    Q_PROPERTY(bool pitchReversed READ pitchReversed NOTIFY axisMappingsChanged)
    Q_PROPERTY(bool yawReversed READ yawReversed NOTIFY axisMappingsChanged)

public:
    RadioJoystick(Vehicle& vehicle, Payload& payload, QObject* parent);

    bool enabled() const { return _enabled; }

    void setEnabled(bool enabled);

    bool inputAvailable() const { return !_channelValues.isEmpty(); }

    QList<int> channelValues() const { return _channelValues; }

    QStringList channelLabels() const;

    int buttonCount() const { return _channelCount; }

    QStringList buttonActions() const;
    QStringList assignableActionTitles() const;

    QString buttonActionNone() const { return tr("No Action"); }

    int pitchChannel() const { return _pitchChannel; }

    int yawChannel() const { return _yawChannel; }

    bool pitchReversed() const { return _pitchReversed; }

    bool yawReversed() const { return _yawReversed; }

    Q_INVOKABLE void setButtonAction(int button, const QString& title);
    Q_INVOKABLE bool buttonActiveLow(int button) const;
    Q_INVOKABLE void setButtonActiveLow(int button, bool activeLow);
    Q_INVOKABLE void setAxisMapping(bool pitch, int channel, bool reversed);

signals:
    void enabledChanged();
    void channelValuesChanged();
    void buttonActionsChanged();
    void axisMappingsChanged();

private:
    enum class ButtonAction
    {
        None,
        PitchUp,
        PitchDown,
        YawLeft,
        YawRight,
        Center,
        Count
    };

    static constexpr int _channelCount = 18;

    void _loadSettings();
    void _saveSettings() const;
    void _channelsReceived(const QList<int>& values);
    void _checkReceiver();
    bool _receiverHealthy() const;
    void _clearInput();
    void _stop();
    bool _channelValid(int channel) const;
    double _axisValue(int channel, bool reversed) const;

    Vehicle& _vehicle;
    Payload& _payload;
    QString _settingsGroup;
    QList<int> _channelValues;
    QTimer _inputTimeout;
    std::array<ButtonAction, _channelCount> _buttonActions{};
    std::array<bool, _channelCount> _buttonActiveLow{};
    std::array<bool, _channelCount> _pressed{};
    int _pitchChannel = 0;
    int _yawChannel = 0;
    bool _pitchReversed = false;
    bool _yawReversed = false;
    bool _enabled = false;
    bool _waitingForNeutral = true;
    double _pitchRate = 0.0;
    double _yawRate = 0.0;
};
