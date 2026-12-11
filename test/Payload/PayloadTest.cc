#include "PayloadTest.h"

#include <utility>

#include "MT11PayloadBackend.h"
#include "NetworkPayloadDiscovery.h"
#include "Payload.h"
#include "PayloadBackend.h"
#include "SiyiA8PayloadBackend.h"

class TestPayloadBackend : public PayloadBackend
{
public:
    TestPayloadBackend(QString id, bool available, bool supportsPhoto, PayloadTypes::CommandResult result)
        : _id(std::move(id)), _available(available), _supportsPhoto(supportsPhoto), _result(result)
    {}

    QString id() const override { return _id; }

    QString name() const override { return _id; }

    bool isAvailable() const override { return _available; }

    bool isNetwork() const override { return false; }

    bool supports(PayloadTypes::Feature feature) const override
    {
        return _supportsPhoto && (feature == PayloadTypes::Feature::Photo);
    }

    PayloadTypes::CommandResult takePhoto() override
    {
        ++photoCalls;
        return _result;
    }

    int photoCalls = 0;

private:
    QString _id;
    bool _available;
    bool _supportsPhoto;
    PayloadTypes::CommandResult _result;
};

void PayloadTest::_siyiAttitudePacket()
{
    const QByteArray packet = SiyiA8PayloadBackend::_attitudePacket(30.0, -20.0);
    QCOMPARE(packet.toHex(' '), QByteArray("55 66 01 04 00 00 00 0e d4 fe 38 ff 85 cf"));
}

void PayloadTest::_siyiRatePacket()
{
    const QByteArray packet = SiyiA8PayloadBackend::_ratePacket(100.0, 100.0);
    QCOMPARE(packet.toHex(' '), QByteArray("55 66 01 02 00 00 00 07 64 64 3d cf"));
}

void PayloadTest::_siyiHardwareIdDetection()
{
    QByteArray packet = QByteArray::fromHex("55 66 02 0C 00 43 02 02 37 33 30 32 32 32 34 38 35 31 00 00 47 0D");
    QByteArray payload;
    QVERIFY(NetworkPayloadDiscovery::_validResponse(packet, payload));
    QCOMPARE(payload, QByteArray::fromHex("37 33 30 32 32 32 34 38 35 31"));
    QVERIFY(SiyiA8PayloadBackend::_identifyHardwareId(payload));

    QVERIFY(!SiyiA8PayloadBackend::_identifyHardwareId(QByteArray::fromHex("38 41 30 32 32 32 37 37 37 35")));
}

void PayloadTest::_mt11HardwareIdDetection()
{
    QByteArray packet = QByteArray::fromHex("55 66 02 0C 00 01 00 02 38 41 30 32 32 32 37 37 37 35 00 00 26 0E");
    QByteArray payload;
    QVERIFY(NetworkPayloadDiscovery::_validResponse(packet, payload));
    QCOMPARE(payload, QByteArray::fromHex("38 41 30 32 32 32 37 37 37 35"));
    QVERIFY(MT11PayloadBackend::_identifyHardwareId(payload));
    QVERIFY(!MT11PayloadBackend::_identifyHardwareId(QByteArray("XX")));
}

void PayloadTest::_mt11CommandPackets()
{
    QCOMPARE(MT11PayloadBackend::_attitudePacket(30.0, -20.0).toHex(' '),
             QByteArray("55 66 01 04 00 00 00 0e d4 fe 38 ff 85 cf"));
    QCOMPARE(MT11PayloadBackend::_ratePacket(100.0, 100.0).toHex(' '),
             QByteArray("55 66 01 02 00 00 00 07 64 64 3d cf"));
}

void PayloadTest::_routingFallback()
{
    Payload payload;
    auto first =
        new TestPayloadBackend(QStringLiteral("mavlink"), true, true, PayloadTypes::CommandResult::Unsupported);
    auto second = new TestPayloadBackend(QStringLiteral("network"), true, true, PayloadTypes::CommandResult::Accepted);
    payload.addBackend(first);
    payload.addBackend(second);

    QCOMPARE(payload.takePhoto(), static_cast<int>(PayloadTypes::CommandResult::Accepted));
    QCOMPARE(first->photoCalls, 1);
    QCOMPARE(second->photoCalls, 1);
}

void PayloadTest::_ambiguousCommandDoesNotRetry()
{
    expectLogMessage("Payload.Payload", QtWarningMsg,
                     QRegularExpression(QStringLiteral(
                         "Payload command stopped for backend:.*Ambiguous|Payload command stopped for backend:")));
    Payload payload;
    auto first = new TestPayloadBackend(QStringLiteral("mavlink"), true, true, PayloadTypes::CommandResult::Ambiguous);
    auto second = new TestPayloadBackend(QStringLiteral("network"), true, true, PayloadTypes::CommandResult::Accepted);
    payload.addBackend(first);
    payload.addBackend(second);

    QCOMPARE(payload.takePhoto(), static_cast<int>(PayloadTypes::CommandResult::Ambiguous));
    verifyExpectedLogMessage();
    QCOMPARE(first->photoCalls, 1);
    QCOMPARE(second->photoCalls, 0);
}

UT_REGISTER_TEST(PayloadTest, TestLabel::Unit)
