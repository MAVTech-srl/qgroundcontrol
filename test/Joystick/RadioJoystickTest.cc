#include "RadioJoystickTest.h"

#include <QtCore/QPointF>

#include "GimbalControllerSettings.h"
#include "Payload.h"
#include "PayloadBackend.h"
#include "RadioJoystick.h"
#include "SettingsManager.h"
#include "Vehicle.h"

namespace {
class RateRecorder : public PayloadBackend
{
public:
    QString id() const override { return QStringLiteral("radio-test"); }

    QString name() const override { return id(); }

    bool isAvailable() const override { return true; }

    bool isNetwork() const override { return false; }

    bool supports(PayloadTypes::Feature feature) const override
    {
        return feature == PayloadTypes::Feature::AttitudeRate;
    }

    PayloadTypes::CommandResult setRate(double pitch, double yaw) override
    {
        rates.append(QPointF(pitch, yaw));
        return PayloadTypes::CommandResult::Accepted;
    }

    QList<QPointF> rates;
};
}  // namespace

void RadioJoystickTest::_gimbalRatesStopAndRequireNeutralAfterTelemetryLoss()
{
    Vehicle* const activeVehicle = vehicle();
    QVERIFY(activeVehicle);
    Payload payload;
    auto* recorder = new RateRecorder();
    payload.addBackend(recorder);
    RadioJoystick joystick(*activeVehicle, payload, nullptr);
    joystick.setAxisMapping(true, 1, false);
    joystick.setButtonAction(1, joystick.assignableActionTitles().at(4));
    joystick.setButtonActiveLow(1, true);

    const auto sample = [activeVehicle](int pitch, int yaw) { emit activeVehicle->rcChannelsRawChanged({pitch, yaw}); };
    const double speed =
        SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();

    sample(2000, 1000);
    joystick.setEnabled(true);
    QVERIFY(joystick.enabled());
    sample(2000, 1000);
    QVERIFY(recorder->rates.isEmpty());

    sample(1500, 2000);
    sample(2000, 1000);
    QCOMPARE(recorder->rates, QList<QPointF>{QPointF(speed, speed)});
    sample(2000, 2000);
    QCOMPARE(recorder->rates.constLast(), QPointF(speed, 0));
    QTRY_VERIFY_WITH_TIMEOUT(!joystick.inputAvailable(), 3000);
    QCOMPARE(recorder->rates.constLast(), QPointF());

    const qsizetype countAfterStop = recorder->rates.size();
    sample(2000, 1000);
    QCOMPARE(recorder->rates.size(), countAfterStop);
    sample(1500, 2000);
    sample(1500, 1000);
    QCOMPARE(recorder->rates.constLast(), QPointF(0, speed));
    joystick.setEnabled(false);
    QCOMPARE(recorder->rates.constLast(), QPointF());
}

UT_REGISTER_TEST(RadioJoystickTest, TestLabel::Unit, TestLabel::Joystick)
