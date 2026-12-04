#pragma once

#include "VehicleTest.h"

class RadioJoystickTest : public VehicleTest
{
    Q_OBJECT

private slots:
    void _gimbalRatesStopAndRequireNeutralAfterTelemetryLoss();
    void _restoresMappingsAndEnableSetting();
};
