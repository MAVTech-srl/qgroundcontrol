#pragma once

#include "UnitTest.h"

class PayloadTest : public UnitTest
{
    Q_OBJECT

private slots:
    void _siyiAttitudePacket();
    void _siyiRatePacket();
    void _siyiHardwareIdDetection();
    void _mt11HardwareIdDetection();
    void _mt11CommandPackets();
    void _mt11ZoomPackets();
    void _mt11ThermalPalettePackets();
    void _mt11TrackingPackets();
    void _mt11RangefinderPackets();
    void _mt11TargetSolution();
    void _networkCaptureFailures_data();
    void _networkCaptureFailures();
    void _routingFallback();
    void _ambiguousCommandDoesNotRetry();
};
