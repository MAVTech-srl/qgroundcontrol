#pragma once

#include <QtCore/QSize>
#include <QtCore/QTimer>
#include <QtNetwork/QUdpSocket>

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

    PayloadTypes::CommandResult setAttitude(double pitchDeg, double yawDeg) override;
    PayloadTypes::CommandResult setRate(double pitchRateDegS, double yawRateDegS) override;
    PayloadTypes::CommandResult center() override;
    PayloadTypes::CommandResult setYawLock(bool lock) override;
    PayloadTypes::CommandResult onScreenControl(float panPct, float tiltPct, bool clickAndPoint, bool clickAndDrag) override;
    PayloadTypes::CommandResult toggleVideoRecording() override;
    PayloadTypes::CommandResult takePhoto() override;
    PayloadTypes::CommandResult setZoomLevel(double level) override;
    PayloadTypes::CommandResult setViewMode(PayloadTypes::ViewMode mode) override;
    PayloadTypes::CommandResult setThermalPalette(int palette) override;
    PayloadTypes::CommandResult setTrackingEnabled(bool enabled) override;
    PayloadTypes::CommandResult trackPoint(const QPointF& point) override;
    PayloadTypes::CommandResult trackRectangle(const QRectF& rectangle) override;
    PayloadTypes::CommandResult stopTracking() override;
    PayloadTypes::CommandResult setRangefinderEnabled(bool enabled) override;
    PayloadTypes::CommandResult measureRange() override;
    void handleProtocolReply(quint8 command, const QByteArray& payload) override;

    double absolutePitch() const override { return _pitchDeg; }

    double bodyYaw() const override { return _yawDeg; }

    double absoluteYaw() const override;
    bool yawLock() const override { return _yawLock; }

    double zoomLevel() const override { return _zoomLevel; }
    PayloadTypes::ViewMode viewMode() const override { return _viewMode; }
    bool trackingEnabled() const override { return _trackingEnabled; }
    bool rangefinderEnabled() const override { return _rangefinderEnabled; }
    double range() const override { return _range; }
    QGeoCoordinate targetCoordinate() const override { return _targetCoordinate; }

private:
    void _identified(const QByteArray& hardwareIdPayload);
    static bool _identifyHardwareId(const QByteArray& hardwareIdPayload);
    void _setAvailable(bool available);
    bool _sendPacket(const QByteArray& packet);
    static QByteArray _attitudePacket(double yawDeg, double pitchDeg);
    static QByteArray _ratePacket(double yawRateDegS, double pitchRateDegS);
    static QByteArray _zoomPacket(double level);
    static QByteArray _thermalPalettePacket(int palette);
    static QByteArray _trackingModePacket(bool enabled);
    static QByteArray _trackingPointPacket(const QPointF& point, const QSize& videoSize);
    static QByteArray _trackingRectanglePacket(const QRectF& rectangle, const QSize& videoSize);
    static QByteArray _stopTrackingPacket();
    static QByteArray _rangefinderEnablePacket(bool enabled);
    static const QByteArray& _rangefinderRequestPacket();
    static const QByteArray& _attitudeRequestPacket();
    static QGeoCoordinate _targetCoordinateFor(const QGeoCoordinate& vehiclePosition, double range, double pitch, double azimuth);
    void _updateTargetSolution();

    Vehicle* _vehicle = nullptr;
    QTimer _zoomTimer;
    QTimer _rateTimer;
    QTimer _recordingStatusTimer;
    QTimer _rangefinderTimer;
    QTimer _targetSolutionTimer;
    QUdpSocket _socket;
    QString _host;
    bool _available = false;
    double _pitchDeg = qQNaN();
    double _yawDeg = qQNaN();
    bool _yawLock = false;
    double _pitchRate = 0.0;
    double _yawRate = 0.0;
    double _zoomLevel = 1.0;
    double _pendingZoomLevel = 1.0;
    PayloadTypes::ViewMode _viewMode = PayloadTypes::ViewMode::Visible;
    bool _trackingEnabled = false;
    bool _rangefinderEnabled = false;
    double _range = qQNaN();
    QGeoCoordinate _targetCoordinate;

    static constexpr quint16 _commandPort = 37260;
};
