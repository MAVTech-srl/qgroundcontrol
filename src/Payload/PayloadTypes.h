#pragma once

#include <QtCore/QObject>
#include <QtQmlIntegration/QtQmlIntegration>

class PayloadTypes : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

public:
    enum class Feature
    {
        Attitude,
        AttitudeRate,
        Center,
        YawLock,
        Retract,
        Zoom,
        Photo,
        VideoRecording,
        VisibleView,
        ThermalView,
        SplitView,
        ThermalPalette,
        PointTracking,
        RectangleTracking,
        Rangefinder
    };
    Q_ENUM(Feature)

    enum class CommandResult
    {
        Accepted,
        Unsupported,
        NotConnected,
        Busy,
        ProtocolError,
        Ambiguous
    };
    Q_ENUM(CommandResult)

    enum class ViewMode
    {
        Visible,
        Thermal,
        SideBySide,
        PictureInPicture
    };
    Q_ENUM(ViewMode)
};
