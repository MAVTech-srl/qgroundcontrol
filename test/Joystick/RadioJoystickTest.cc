#include "RadioJoystickTest.h"

#include <QtCore/QPointF>
#include <QtCore/QSettings>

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
        return feature == PayloadTypes::Feature::AttitudeRate || feature == PayloadTypes::Feature::Attitude;
    }

    PayloadTypes::CommandResult setRate(double pitch, double yaw) override
    {
        rates.append(QPointF(pitch, yaw));
        return PayloadTypes::CommandResult::Accepted;
    }

    PayloadTypes::CommandResult setAttitude(double pitch, double yaw) override
    {
        attitudes.append(QPointF(pitch, yaw));
        return PayloadTypes::CommandResult::Accepted;
    }

    QList<QPointF> rates;
    QList<QPointF> attitudes;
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
    joystick.setAxisMapping(RadioJoystick::Pitch, 0, 1, false);
    joystick.setButtonMapping(RadioJoystick::YawRight, 0, 2, true);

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

void RadioJoystickTest::_restoresMappingsAndEnableSetting()
{
    Vehicle* const activeVehicle = vehicle();
    QVERIFY(activeVehicle);
    QSettings settings;
    settings.beginGroup(QStringLiteral("RadioJoystick/%1").arg(activeVehicle->id()));
    settings.setValue(QStringLiteral("pitchChannel"), 1);
    settings.setValue(QStringLiteral("buttonActions"), QVariantList{0, 0, 0, 0, 4});
    settings.setValue(QStringLiteral("buttonActiveLow"), QVariantList{false, false, false, false, true});

    Payload payload;
    auto* recorder = new RateRecorder();
    payload.addBackend(recorder);
    const auto sample = [activeVehicle](int first, int second, int third, int fourth) {
        emit activeVehicle->rcChannelsRawChanged({first, second, third, fourth, 2000});
    };
    {
        RadioJoystick joystick(*activeVehicle, payload, nullptr);
        QCOMPARE(joystick.axisMappings(), (QVariantList{1, 0, 0, 0}));
        QCOMPARE(joystick.buttonMappings().at(RadioJoystick::YawRight * 2).toInt(), -5);
        joystick.setAxisMapping(RadioJoystick::Pitch, 1, 2, true);
        joystick.setButtonMapping(RadioJoystick::LookDown, 0, 3, false);
        joystick.setButtonMapping(RadioJoystick::LookDown, 1, 4, true);
        sample(1500, 1500, 1000, 2000);
        joystick.setEnabled(true);
    }

    RadioJoystick joystick(*activeVehicle, payload, nullptr);
    QVERIFY(joystick.enabled());
    sample(1500, 1500, 2000, 2000);
    QVERIFY(recorder->attitudes.isEmpty());
    sample(1500, 1500, 1000, 2000);
    sample(1650, 2000, 1000, 2000);
    const double speed =
        SettingsManager::instance()->gimbalControllerSettings()->joystickButtonsSpeed()->rawValue().toDouble();
    QVERIFY(!recorder->rates.isEmpty());
    QCOMPARE(recorder->rates.constLast(), QPointF(-speed, 0));
    sample(1500, 1500, 1000, 1000);
    QCOMPARE(recorder->rates.constLast(), QPointF());
    QCOMPARE(recorder->attitudes, QList<QPointF>{QPointF(-90, 0)});
    sample(1500, 1500, 2000, 1000);
    QCOMPARE(recorder->attitudes.size(), 1);
    sample(1500, 1500, 1000, 2000);
    sample(1500, 1500, 2000, 2000);
    QCOMPARE(recorder->attitudes.size(), 2);
}

UT_REGISTER_TEST(RadioJoystickTest, TestLabel::Unit, TestLabel::Joystick)
