#include "PayloadTest.h"

#include <QtCore/QScopeGuard>
#include <QtNetwork/QHostAddress>
#include <QtTest/QSignalSpy>
#include <utility>

#include "MT11PayloadBackend.h"
#include "NetworkPayloadDiscovery.h"
#include "Payload.h"
#include "PayloadBackend.h"
#include "QGCLoggingCategoryManager.h"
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

void PayloadTest::_mt11ZoomPackets()
{
    QCOMPARE(MT11PayloadBackend::_zoomPacket(0.0).mid(8, 2).toHex(), QByteArray("0100"));
    QCOMPARE(MT11PayloadBackend::_zoomPacket(100.0).mid(8, 2).toHex(), QByteArray("1e00"));
}

void PayloadTest::_mt11ThermalPalettePackets()
{
    QCOMPARE(MT11PayloadBackend::_thermalPalettePacket(0).toHex(' '), QByteArray("55 66 01 01 00 00 00 1b 00 d0 54"));
    QCOMPARE(MT11PayloadBackend::_thermalPalettePacket(5).toHex(' '), QByteArray("55 66 01 01 00 00 00 1b 05 75 04"));
    QCOMPARE(MT11PayloadBackend::_thermalPalettePacket(11).toHex(' '), QByteArray("55 66 01 01 00 00 00 1b 0b bb e5"));
    QCOMPARE(MT11PayloadBackend::_thermalPalettePacket(-1), MT11PayloadBackend::_thermalPalettePacket(0));
    QCOMPARE(MT11PayloadBackend::_thermalPalettePacket(12), MT11PayloadBackend::_thermalPalettePacket(11));
}

void PayloadTest::_mt11TrackingPackets()
{
    QCOMPARE(MT11PayloadBackend::_trackingModePacket(true).toHex(' '),
             QByteArray("55 66 01 01 00 00 00 55 01 32 6a"));
    QCOMPARE(MT11PayloadBackend::_trackingModePacket(false).toHex(' '),
             QByteArray("55 66 01 01 00 00 00 55 00 13 7a"));
    QCOMPARE(MT11PayloadBackend::_trackingPointPacket(QPointF(0.5, 0.5), QSize(1280, 720)).toHex(' '),
             QByteArray("55 66 01 09 00 00 00 56 01 80 02 68 01 00 00 00 00 67 1a"));
    QCOMPARE(
        MT11PayloadBackend::_trackingRectanglePacket(QRectF(0.25, 0.1, 0.5, 0.8), QSize(1280, 720)).toHex(' '),
        QByteArray("55 66 01 09 00 00 00 56 01 40 01 48 00 bf 03 87 02 cf 88"));
    QCOMPARE(MT11PayloadBackend::_stopTrackingPacket().toHex(' '),
             QByteArray("55 66 01 09 00 00 00 56 00 00 00 00 00 00 00 00 00 2d 94"));

    MT11PayloadBackend backend(nullptr, nullptr);
    QVERIFY(!backend.trackingEnabled());
    backend.handleProtocolReply(0x55, QByteArray::fromHex("01 00"));
    QVERIFY(backend.trackingEnabled());
    backend.handleProtocolReply(0x55, QByteArray::fromHex("00 00"));
    QVERIFY(!backend.trackingEnabled());
}

void PayloadTest::_mt11RangefinderPackets()
{
    QCOMPARE(MT11PayloadBackend::_rangefinderEnablePacket(true).toHex(' '), QByteArray("55 66 01 01 00 00 00 32 01 8f f8"));
    QCOMPARE(MT11PayloadBackend::_rangefinderEnablePacket(false).toHex(' '), QByteArray("55 66 01 01 00 00 00 32 00 ae e8"));
    QCOMPARE(MT11PayloadBackend::_rangefinderRequestPacket().toHex(' '), QByteArray("55 66 01 00 00 00 00 15 d1 96"));
    QCOMPARE(MT11PayloadBackend::_attitudeRequestPacket().toHex(' '), QByteArray("55 66 01 00 00 00 00 0d e8 05"));

    MT11PayloadBackend backend(nullptr, nullptr);
    QVERIFY(!backend.rangefinderEnabled());
    QVERIFY(std::isnan(backend.range()));
    backend.handleProtocolReply(0x15, QByteArray::fromHex("26 00"));
    QCOMPARE(backend.range(), 3.8);
    backend.handleProtocolReply(0x0D, QByteArray::fromHex("2C 01 38 FF 00 00 00 00 00 00 00 00"));
    QCOMPARE(backend.absolutePitch(), -20.0);
    QCOMPARE(backend.bodyYaw(), -30.0);
}

void PayloadTest::_mt11TargetSolution()
{
    const QGeoCoordinate target =
        MT11PayloadBackend::_targetCoordinateFor(QGeoCoordinate(0.0, 0.0, 100.0), 100.0, -30.0, 90.0);
    QVERIFY(target.isValid());
    QCOMPARE(target.altitude(), 50.0);
    QVERIFY(qAbs(QGeoCoordinate(0.0, 0.0).distanceTo(target) - 100.0 * std::sqrt(3.0) / 2.0) < 1.0);
    QVERIFY(!MT11PayloadBackend::_targetCoordinateFor(QGeoCoordinate(), 100.0, -30.0, 90.0).isValid());
}

void PayloadTest::_networkCaptureFailures_data()
{
    QTest::addColumn<bool>("isSiyiA8");
    QTest::newRow("SIYI A8") << true;
    QTest::newRow("MT11") << false;
}

void PayloadTest::_networkCaptureFailures()
{
    QFETCH(bool, isSiyiA8);
    Payload payload;
    SiyiA8PayloadBackend siyi(nullptr, nullptr);
    MT11PayloadBackend mt11(nullptr, nullptr);
    siyi._host = QHostAddress(QHostAddress::LocalHost).toString();
    mt11._host = siyi._host;
    siyi._setAvailable(true);
    mt11._setAvailable(true);

    PayloadBackend* const backend = isSiyiA8 ? static_cast<PayloadBackend*>(&siyi) : &mt11;
    payload.addBackend(backend);
    QCOMPARE(payload.networkPhotoCount(), 0);
    QCOMPARE(payload.networkRecordingStartedAt(), 0);
    QUdpSocket& commandSocket = isSiyiA8 ? siyi._socket : mt11._socket;
    QUdpSocket cameraSocket;
    QVERIFY(cameraSocket.bind(QHostAddress(QHostAddress::LocalHost)));

    QCOMPARE(backend->takePhoto(), PayloadTypes::CommandResult::Accepted);
    QVERIFY(commandSocket.localPort() > 0);
    QSignalSpy replySpy(&commandSocket, &QUdpSocket::readyRead);
    const auto sendReply = [&](const QByteArray& packet) {
        QCOMPARE(cameraSocket.writeDatagram(packet, QHostAddress::LocalHost, commandSocket.localPort()), packet.size());
        QVERIFY(replySpy.wait());
    };

    const QString category = QStringLiteral("API.QGCApplication");
    auto* const logging = QGCLoggingCategoryManager::instance();
    const bool wasEnabled = logging->isCategoryEnabled(category);
    logging->setCategoryEnabled(category, true);
    const auto restoreLogging = qScopeGuard([&] { logging->setCategoryEnabled(category, wasEnabled); });

    sendReply(QByteArray::fromHex("55 66 02 01 00 02 00 0B 01 68 00"));
    expectLogMessage("API.QGCApplication", QtDebugMsg,
                     QRegularExpression(QStringLiteral("showCriticalVehicleMessage.*") + backend->name() +
                                        QStringLiteral(" could not take a photo")));
    sendReply(QByteArray::fromHex("55 66 02 01 00 02 00 0B 01 68 72"));
    verifyExpectedLogMessage();
    QCOMPARE(payload.networkPhotoCount(), 0);

    QSignalSpy photoCaptured(&payload, &Payload::networkPhotoCaptured);
    sendReply(QByteArray::fromHex("55 66 02 01 00 04 00 0B 00 D0 00"));
    QCOMPARE(payload.networkPhotoCount(), 0);
    QCOMPARE(photoCaptured.count(), 0);
    sendReply(QByteArray::fromHex("55 66 02 01 00 04 00 0B 00 D0 45"));
    QCOMPARE(payload.networkPhotoCount(), 1);
    QCOMPARE(photoCaptured.count(), 1);

    QCOMPARE(backend->toggleVideoRecording(), PayloadTypes::CommandResult::Accepted);
    sendReply(QByteArray::fromHex("55 66 02 01 00 03 00 0B 04 79 00"));
    expectLogMessage("API.QGCApplication", QtDebugMsg,
                     QRegularExpression(QStringLiteral("showCriticalVehicleMessage.*") + backend->name() +
                                        QStringLiteral(" video recording command failed")));
    sendReply(QByteArray::fromHex("55 66 02 01 00 03 00 0B 04 79 54"));
    verifyExpectedLogMessage();
    QCOMPARE(payload.networkRecordingStartedAt(), 0);

    sendReply(QByteArray::fromHex("55 66 02 01 00 05 00 0B 05 C1 63"));
    const qint64 startedAt = payload.networkRecordingStartedAt();
    QVERIFY(startedAt > 0);
    sendReply(QByteArray::fromHex("55 66 02 07 00 07 00 0A 00 00 00 01 01 01 00 64 91"));
    QCOMPARE(payload.networkRecordingStartedAt(), startedAt);
    sendReply(QByteArray::fromHex("55 66 02 01 00 06 00 0B 06 7E C8"));
    QCOMPARE(payload.networkRecordingStartedAt(), 0);

    // Older firmware can report recording state through system information only.
    sendReply(QByteArray::fromHex("55 66 02 07 00 07 00 0A 00 00 00 01 01 01 00 64 91"));
    QVERIFY(payload.networkRecordingStartedAt() > 0);
    sendReply(QByteArray::fromHex("55 66 02 08 00 08 00 0A 00 00 00 00 01 01 00 00 A8 17"));
    QCOMPARE(payload.networkRecordingStartedAt(), 0);

    if (!isSiyiA8) {
        sendReply(QByteArray::fromHex("55 66 02 02 00 07 00 15 26 00 13 0A"));
        QCOMPARE(payload.range(), 3.8);
    }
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
