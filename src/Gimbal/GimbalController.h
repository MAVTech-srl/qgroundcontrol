#pragma once

#include <QtCore/QProcess>
#include <QtCore/QTimer>
#include <QtQmlIntegration/QtQmlIntegration>
#include <QtNetwork/QUdpSocket>

#include "Gimbal.h"
#include "MAVLinkMessageType.h"
#include "VehicleTypes.h"

class QmlObjectListModel;
class Vehicle;

class GimbalController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_MOC_INCLUDE("QmlObjectListModel.h")

    Q_PROPERTY(Gimbal*              activeGimbal    READ activeGimbal WRITE setActiveGimbal NOTIFY activeGimbalChanged)
    Q_PROPERTY(QmlObjectListModel*  gimbals         READ gimbals                            CONSTANT)
    Q_PROPERTY(bool                 gimbalConnected READ gimbalConnected                    NOTIFY gimbalConnectedChanged)
    Q_PROPERTY(bool                 networkGimbalConnected READ networkGimbalConnected     NOTIFY networkGimbalConnectedChanged)

public:
    GimbalController(Vehicle *vehicle);
    ~GimbalController();

    Gimbal *activeGimbal() const { return _activeGimbal; }
    QmlObjectListModel *gimbals() const { return _gimbals; }
    bool gimbalConnected() const { return _activeGimbal != nullptr; }
    bool networkGimbalConnected() const { return _networkGimbalConnected; }

    void setActiveGimbal(Gimbal *gimbal);

    void sendPitchYawFlags(uint32_t flags);
    Q_INVOKABLE void gimbalOnScreenControl(float panpct, float tiltpct, bool clickAndPoint, bool clickAndDrag, bool rateControl, bool retract = false, bool neutral = false, bool yawlock = false);
    Q_INVOKABLE void sendPitchBodyYaw(float pitch, float yaw, bool showError = true);
    Q_INVOKABLE void sendPitchAbsoluteYaw(float pitch, float yaw, bool showError = true);
    Q_INVOKABLE void setGimbalRetract(bool set);
    Q_INVOKABLE void setGimbalYawLock(bool set);
    Q_INVOKABLE void acquireGimbalControl();
    Q_INVOKABLE void releaseGimbalControl();
    Q_INVOKABLE void sendRate();
    Q_INVOKABLE bool toggleNetworkVideoRecording();
    Q_INVOKABLE bool takeNetworkPhoto();

    /// Send gimbal attitude rates directly without using active gimbal's rate properties
    /// @param pitch_rate_deg_s Pitch rate in degrees per second
    /// @param yaw_rate_deg_s Yaw rate in degrees per second
    Q_INVOKABLE void sendGimbalRate(float pitch_rate_deg_s, float yaw_rate_deg_s);

signals:
    void activeGimbalChanged();
    void showAcquireGimbalControlPopup(); // This triggers a popup in QML asking the user for aproval to take control
    void gimbalConnectedChanged();
    void networkGimbalConnectedChanged();

public slots:
    // These slots are conected with joysticks for button control
    void gimbalYawLock(bool yawLock) { setGimbalYawLock(yawLock); }
    Q_INVOKABLE void centerGimbal();
    void gimbalPitchStart(int direction);
    void gimbalYawStart(int direction);
    void gimbalPitchStop();
    void gimbalYawStop();

private slots:
    void _initialConnectCompleted();
    void _mavlinkMessageReceived(const mavlink_message_t& message);
    void _rateSenderTimeout();
    void _startNetworkGimbalPing();
    void _networkGimbalPingFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void _rtspUrlChanged();

private:
    struct GimbalPairId {
        GimbalPairId() = default;
        GimbalPairId(uint8_t _managerCompid, uint8_t _deviceId)
            : managerCompid(_managerCompid)
            , deviceId(_deviceId) {}

        // In order to use this as a key, we need to implement <,
        bool operator<(const GimbalPairId &other) const {
            // We compare managerCompid primarily, if they are equal, we compare the deviceId
            if (managerCompid < other.managerCompid) {
                return true;
            } else if (managerCompid > other.managerCompid) {
                return false;
            } else if (deviceId < other.deviceId) {
                return true;
            } else {
                return false;
            }
        }

        bool operator==(const GimbalPairId &other) const {
            return (managerCompid == other.managerCompid) && (deviceId == other.deviceId);
        }

        uint8_t managerCompid = 0;
        uint8_t deviceId = 0;
    };

    void _requestGimbalInformation(uint8_t compid);
    static void _requestMessageResultHandler(void* resultHandlerData, MAV_RESULT result, VehicleTypes::RequestMessageResultHandlerFailureCode_t failureCode, const mavlink_message_t& message);
    void _handleHeartbeat(const mavlink_message_t &message);
    void _handleGimbalManagerInformation(const mavlink_message_t &message);
    void _handleGimbalManagerStatus(const mavlink_message_t &message);
    void _handleGimbalDeviceAttitudeStatus(const mavlink_message_t &message);
    void _checkComplete(Gimbal &gimbal, GimbalPairId pairId);
    bool _tryGetGimbalControl();
    bool _yawInVehicleFrame(uint32_t flags);
    void _updateRtspHost();
    void _setNetworkGimbalConnected(bool connected);
    bool _sendNetworkGimbalPacket(const QByteArray &packet);
    static void _appendNetworkGimbalCrc(QByteArray &packet);
    static QByteArray _networkGimbalAttitudePacket(float yawDeg, float pitchDeg);
    static QByteArray _networkGimbalRatePacket(float yawRateDegS, float pitchRateDegS);

    void _sendGimbalAttitudeRates(float pitch_rate_deg_s, float yaw_rate_deg_s);

    QTimer _rateSenderTimer;
    QTimer _networkPingTimer;
    QProcess _networkPingProcess;
    QUdpSocket _networkGimbalSocket;
    QString _networkGimbalHost;
    QString _pingProcessHost;
    unsigned _networkPingFailures = 0;
    bool _networkPingUnavailableLogged = false;
    bool _networkGimbalConnected = false;
    Gimbal *_networkGimbal = nullptr;
    Vehicle *_vehicle = nullptr;
    Gimbal *_activeGimbal = nullptr;
    int _pendingInformationRequestCompId = -1; ///< compid of in-flight GIMBAL_MANAGER_INFORMATION request, -1 if none

    struct PotentialGimbalManager {
        unsigned requestGimbalManagerInformationRetries = 6;
        bool receivedGimbalManagerInformation = false;
    };
    QMap<uint8_t, PotentialGimbalManager> _potentialGimbalManagers; // key is compid

    QMap<GimbalPairId, Gimbal*> _potentialGimbals;
    QmlObjectListModel *_gimbals = nullptr;
    bool _initialConnectComplete = false;

    static constexpr const char *_gimbalFactGroupNamePrefix = "gimbal";
    static constexpr quint16 _networkGimbalPort = 37260;
};
