#pragma once

#include "UnitTest.h"

class PayloadTest : public UnitTest
{
    Q_OBJECT

private slots:
    void _siyiAttitudePacket();
    void _siyiRatePacket();
    void _routingFallback();
    void _ambiguousCommandDoesNotRetry();
};
