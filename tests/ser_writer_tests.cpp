#include "recording/ser_reader.h"
#include "recording/ser_writer.h"

#include <QtCore/QBuffer>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

#include <chrono>

namespace {

uint64_t word(const QByteArray& bytes, int offset, int count)
{
    uint64_t value = 0;
    for (int i = 0; i < count; ++i)
        value |= static_cast<uint64_t>(static_cast<unsigned char>(bytes[offset + i])) << (i * 8);
    return value;
}

// Simulates a full disk by accepting writes only up to a set byte position.
class LimitedBuffer : public QBuffer
{
public:
    qint64 limit{0};
protected:
    qint64 writeData(const char* bytes, qint64 count) override
    {
        const qint64 allowed = std::min(count, limit - pos());
        if (allowed <= 0) { setErrorString("simulated full disk"); return -1; }
        return QBuffer::writeData(bytes, allowed);
    }
};

// Simulates a write failure at a specific byte offset (e.g. header Observer field).
class OffsetFailBuffer : public QBuffer
{
public:
    qint64 failOffset{-1};
protected:
    qint64 writeData(const char* bytes, qint64 count) override
    {
        if (failOffset >= 0 && pos() == failOffset)
        {
            setErrorString("simulated header write failure");
            return -1;
        }
        return QBuffer::writeData(bytes, count);
    }
};

} // namespace

// Checks exact SER bytes and timestamps, test declarations and interrupted writes.
class SerWriterTest : public QObject
{
    Q_OBJECT
private slots:
    void exactPixelsHeaderAndTimes_data();
    void exactPixelsHeaderAndTimes();
    void failureLeavesZeroFrameCount();
    void changedLayoutIsRefused();
    void testMarkSurvivesWithoutSidecar();
    void aLaterTestFrameMarksTheWholeSource();
    void updateCountWritesChangedObserverMarkBeforeFrameCount();
    void declarationsRejectContradictionsAndLegacyFilesStillInfer();
    void malformedAndTruncatedSerFilesFailGracefully();
    void undatedFramesAnchorTrailerAndPreserveSourceIntervals();
};

void SerWriterTest::exactPixelsHeaderAndTimes_data()
{
    QTest::addColumn<int>("format");
    QTest::addColumn<int>("bits");
    QTest::addColumn<bool>("high");
    QTest::addColumn<int>("bayer");
    QTest::addColumn<int>("colorId");
    QTest::newRow("mono8") << 0 << 8 << false << 0 << 0;
    QTest::newRow("rgb") << 2 << 8 << false << 0 << 100;
    QTest::newRow("mono16-low-bits-set") << 1 << 16 << false << 0 << 0;
    QTest::newRow("low12") << 1 << 12 << false << 0 << 0;
    QTest::newRow("high12") << 1 << 12 << true << 0 << 0;
    for (int pattern = 1; pattern <= 4; ++pattern)
        QTest::newRow(qPrintable(QString("bayer%1").arg(pattern))) << 1 << 12 << true << pattern << pattern + 7;
}

void SerWriterTest::exactPixelsHeaderAndTimes()
{
    QFETCH(int, format); QFETCH(int, bits); QFETCH(bool, high); QFETCH(int, bayer); QFETCH(int, colorId);
    Frame frame;
    frame.width = 4; frame.height = 2;
    frame.format = static_cast<PixelFormat>(format);
    frame.significantBits = bits;
    frame.alignment = high ? BitAlignment::High : BitAlignment::Low;
    frame.bayer = static_cast<BayerPattern>(bayer);
    frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::duration_cast<std::chrono::system_clock::duration>(
        std::chrono::milliseconds{123} + std::chrono::nanoseconds{456700});
    const int shift = high ? 16 - bits : 0;
    for (int i = 0; i < 8; ++i)
    {
        if (format == 1)
        {
            const uint16_t sample = static_cast<uint16_t>((((1u << bits) - 1u) - i * 17) << shift);
            frame.data.push_back(static_cast<uint8_t>(sample & 255));
            frame.data.push_back(static_cast<uint8_t>(sample >> 8));
        }
        else
        {
            for (int c = 0; c < (format == 2 ? 3 : 1); ++c)
                frame.data.push_back(static_cast<uint8_t>(10 * i + c));
        }
    }
    const BudgetVector<uint8_t> original = frame.data;
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath("roundtrip.ser");
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    SerWriter writer(file);
    QString error;
    QVERIFY2(writer.start(frame, "test camera", error), qPrintable(error));
    QVERIFY2(writer.append(frame, error), qPrintable(error));
    frame.timestamp += std::chrono::milliseconds{37};
    frame.data[0] ^= 16;
    QVERIFY2(writer.append(frame, error), qPrintable(error));
    QVERIFY2(writer.finish(error), qPrintable(error));
    QVERIFY(file.flush());
    file.seek(0);
    const QByteArray bytes = file.readAll();
    QCOMPARE(bytes.left(14), QByteArray("LUCAM-RECORDER"));
    QCOMPARE(word(bytes, 18, 4), static_cast<uint64_t>(colorId));
    QCOMPARE(word(bytes, 22, 4), uint64_t{0});
    QCOMPARE(word(bytes, 26, 4), uint64_t{4});
    QCOMPARE(word(bytes, 30, 4), uint64_t{2});
    QCOMPARE(word(bytes, 34, 4), static_cast<uint64_t>(format == 1 ? (high ? 16 : bits) : 8));
    QCOMPARE(word(bytes, 38, 4), uint64_t{2});
    // Per the SER v3 spec, DateTime (offset 162) must be > 0 when a trailer is
    // present; SeleneWatch writes UTC ticks to both DateTime and DateTime_UTC.
    QCOMPARE(word(bytes, 162, 8), uint64_t{621355968001234567});
    // Explicit epoch/layout check, independent of the production time conversion.
    QCOMPARE(word(bytes, 170, 8), uint64_t{621355968001234567});
    QCOMPARE(word(bytes, 178 + static_cast<int>(2 * frame.data.size()), 8), uint64_t{621355968001234567});
    QCOMPARE(bytes.size(), qsizetype{178} + static_cast<qsizetype>(2 * frame.data.size()) + 16);
    file.close();
    SerReader reader;
    std::string reason;
    QVERIFY2(reader.open(std::filesystem::path(path.toStdWString()), 30, reason), reason.c_str());
    QCOMPARE(reader.frameCount(), 2);
    Frame read;
    read.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(0, read, reason), reason.c_str());
    QCOMPARE(read.data, original);
    QVERIFY(read.format == frame.format);
    QVERIFY(read.bayer == frame.bayer);
    QCOMPARE(read.significantBits, bits);
    QVERIFY(read.alignment == frame.alignment);
    QVERIFY(reader.frameTime(1) == frame.timestamp);
    QVERIFY2(reader.readFrame(1, read, reason), reason.c_str());
    QCOMPARE(read.data, frame.data);
}

void SerWriterTest::failureLeavesZeroFrameCount()
{
    Frame frame;
    frame.width = frame.height = 2;
    frame.data = {0, 1, 2, 3};
    for (const qint64 limit : {qint64{100}, qint64{180}, qint64{185}})
    {
        LimitedBuffer output;
        output.limit = limit;
        QVERIFY(output.open(QIODevice::ReadWrite));
        SerWriter writer(output);
        QString error;
        const bool completed = writer.start(frame, "camera", error) && writer.append(frame, error) && writer.finish(error);
        QVERIFY(!completed);
        QVERIFY(!error.isEmpty());
        QVERIFY(!writer.finish(error));
        if (output.data().size() >= 42) QCOMPARE(word(output.data(), 38, 4), uint64_t{0});
    }
}

void SerWriterTest::changedLayoutIsRefused()
{
    Frame frame;
    frame.width = frame.height = 2;
    frame.data = {0, 1, 2, 3};
    QBuffer output;
    QVERIFY(output.open(QIODevice::ReadWrite));
    SerWriter writer(output);
    QString error;
    QVERIFY(writer.start(frame, "camera", error));
    QVERIFY(writer.append(frame, error));
    frame.bayer = BayerPattern::RGGB;
    QVERIFY(!writer.append(frame, error));
    QVERIFY(!writer.finish(error));
    QCOMPARE(word(output.data(), 38, 4), uint64_t{0});
}

void SerWriterTest::testMarkSurvivesWithoutSidecar()
{
    QTemporaryDir directory;
    Frame frame;
    frame.width = frame.height = 2;
    frame.data = {0, 1, 2, 3};
    const QString path = QDir(directory.path()).filePath("test.ser");
    QFile output(path);
    QVERIFY(output.open(QIODevice::WriteOnly));
    SerWriter writer(output);
    QString error;
    QVERIFY(writer.start(frame, "camera", error, true));
    QVERIFY(writer.append(frame, error));
    QVERIFY(writer.finish(error));
    QVERIFY(output.flush());
    output.close();
    SerReader reader;
    std::string reason;
    QVERIFY2(reader.open(std::filesystem::path(path.toStdWString()), 30, reason), reason.c_str());
    Frame read;
    read.data.resize(reader.frameBytes());
    QVERIFY(reader.readFrame(0, read, reason));
    QVERIFY(read.testSource);
    QVERIFY(!read.blip);
}

void SerWriterTest::aLaterTestFrameMarksTheWholeSource()
{
    QTemporaryDir directory;
    const QString path = QDir(directory.path()).filePath("late-test.ser");
    Frame frame;
    frame.width = frame.height = 2; frame.data = {0, 1, 2, 3};
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    SerWriter writer(file);
    QString error;
    QVERIFY(writer.start(frame, "camera", error));
    QVERIFY(writer.append(frame, error));
    frame.syntheticFlash = true;
    QVERIFY(writer.append(frame, error));
    QVERIFY(writer.finish(error));
    QVERIFY(file.flush()); file.close();
    SerReader reader;
    std::string reason;
    QVERIFY2(reader.open(std::filesystem::path(path.toStdWString()), 30, reason), reason.c_str());
    Frame first;
    first.data.resize(reader.frameBytes());
    QVERIFY(reader.readFrame(0, first, reason));
    QVERIFY(first.testSource);
}

void SerWriterTest::updateCountWritesChangedObserverMarkBeforeFrameCount()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath("live-mid-blip.ser");
    Frame frame;
    frame.width = 2;
    frame.height = 2;
    frame.format = PixelFormat::Mono16;
    frame.significantBits = 12;
    frame.alignment = BitAlignment::High;
    frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1'790'000'000};
    frame.data = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80};

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite | QIODevice::Truncate));
    SerWriter writer(file);
    QString error;
    QVERIFY2(writer.start(frame, "live camera", error), qPrintable(error));
    QVERIFY2(writer.append(frame, error), qPrintable(error));
    QVERIFY2(writer.updateCount(error), qPrintable(error));
    QVERIFY(file.flush());

    // Frame 1 introduces a mid-recording test blip; updateCount() must publish
    // TEST DATA + layout before updating FrameCount, with no finish() yet.
    Frame blip = frame;
    blip.timestamp += std::chrono::milliseconds{40};
    blip.syntheticFlash = true;
    blip.data = {0x11, 0x21, 0x31, 0x41, 0x51, 0x61, 0x71, 0x81};
    QVERIFY2(writer.append(blip, error), qPrintable(error));
    QVERIFY2(writer.updateCount(error), qPrintable(error));
    QVERIFY(file.flush());

    // Reopen the flushed snapshot before finish(), simulating a crash after updateCount().
    {
        SerReader snapshot;
        std::string reason;
        QVERIFY2(snapshot.open(std::filesystem::path(path.toStdWString()), 30, reason), reason.c_str());
        QCOMPARE(snapshot.frameCount(), 2);
        Frame read;
        read.data.resize(snapshot.frameBytes());
        QVERIFY2(snapshot.readFrame(0, read, reason), reason.c_str());
        QVERIFY(read.testSource);
        QCOMPARE(read.significantBits, 12);
        QCOMPARE(read.alignment, BitAlignment::High);
        QCOMPARE(read.data, frame.data);
        QVERIFY2(snapshot.readFrame(1, read, reason), reason.c_str());
        QCOMPARE(read.data, blip.data);
    }

    // Verify the writer restored its append position and can append frame 2 then finish cleanly.
    Frame after = frame;
    after.timestamp += std::chrono::milliseconds{80};
    after.data = {0x12, 0x22, 0x32, 0x42, 0x52, 0x62, 0x72, 0x82};
    QVERIFY2(writer.append(after, error), qPrintable(error));
    QVERIFY2(writer.finish(error), qPrintable(error));
    QVERIFY(file.flush());
    file.close();

    {
        SerReader finished;
        std::string reason;
        QVERIFY2(finished.open(std::filesystem::path(path.toStdWString()), 30, reason), reason.c_str());
        QCOMPARE(finished.frameCount(), 3);
        Frame read;
        read.data.resize(finished.frameBytes());
        QVERIFY2(finished.readFrame(2, read, reason), reason.c_str());
        QVERIFY(read.testSource);
        QCOMPARE(read.significantBits, 12);
        QCOMPARE(read.alignment, BitAlignment::High);
        QCOMPARE(read.data, after.data);
    }

    // If updating the Observer field at offset 42 fails, FrameCount at offset 38
    // must NOT advance to include the unmarked test frame.
    OffsetFailBuffer buf;
    QVERIFY(buf.open(QIODevice::ReadWrite));
    SerWriter failingWriter(buf);
    QVERIFY2(failingWriter.start(frame, "live camera", error), qPrintable(error));
    QVERIFY2(failingWriter.append(frame, error), qPrintable(error));
    QVERIFY2(failingWriter.updateCount(error), qPrintable(error));
    QCOMPARE(word(buf.data(), 38, 4), uint64_t{1});
    QVERIFY2(failingWriter.append(blip, error), qPrintable(error));
    buf.failOffset = 42;
    QVERIFY(!failingWriter.updateCount(error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(word(buf.data(), 38, 4), uint64_t{1});
}

void SerWriterTest::declarationsRejectContradictionsAndLegacyFilesStillInfer()
{
    QBuffer output; QVERIFY(output.open(QIODevice::ReadWrite));
    Frame frame; frame.width=frame.height=2; frame.format=PixelFormat::Mono16;
    frame.significantBits=16; frame.data={16,25,0,25,0,25,0,25};
    SerWriter writer(output); QString error;
    QVERIFY(writer.start(frame,"TEST words",error)); QVERIFY(writer.append(frame,error)); QVERIFY(writer.finish(error));
    QTemporaryDir directory;
    const QString path=QDir(directory.path()).filePath("declaration.ser");
    for (const auto& mark:{QByteArray("SeleneWatch;layout="),QByteArray("SeleneWatch;layout=0L"),
        QByteArray("SeleneWatch;layout=17L"),QByteArray("SeleneWatch;layout=16Z"),
        QByteArray("SeleneWatch;layout=16LH"),QByteArray("SeleneWatch;layout=12L"),
        QByteArray("SeleneWatch TEST DATA"),QByteArray("FireCapture;layout=12L")})
    {
        auto bytes=output.data(); QByteArray field(40,'\0'); std::copy(mark.begin(),mark.end(),field.begin());
        bytes.replace(42,40,field);
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(bytes),bytes.size()); file.close();
        SerReader reader; std::string reason;
        const bool legacy=mark=="SeleneWatch TEST DATA" || mark.startsWith("FireCapture");
        QCOMPARE(reader.open(std::filesystem::path(path.toStdWString()),30,reason),legacy);
        if (legacy)
        {
            Frame read; read.data.resize(reader.frameBytes()); QVERIFY(reader.readFrame(0,read,reason));
            QCOMPARE(read.significantBits,12); QCOMPARE(read.alignment,BitAlignment::High);
            QCOMPARE(read.testSource,mark=="SeleneWatch TEST DATA");
        }
        else QVERIFY(reason.find("layout")!=std::string::npos);
    }
}

void SerWriterTest::malformedAndTruncatedSerFilesFailGracefully()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto writeBytes = [&](const QString& name, const QByteArray& bytes) -> std::filesystem::path {
        const QString p = QDir(dir.path()).filePath(name);
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {};
        if (f.write(bytes) != bytes.size()) return {};
        f.close();
        return std::filesystem::path(p.toStdWString());
    };

    // 1. Empty, truncated header, and invalid magic are rejected with a reason.
    for (const auto& [name, data] : std::vector<std::pair<QString, QByteArray>>{
             {"empty.ser", QByteArray()},
             {"short.ser", QByteArray("LUCAM-RECORDER", 14)},
             {"bad_magic.ser", QByteArray(200, 'X')}})
    {
        SerReader reader;
        std::string reason;
        QVERIFY2(!reader.open(writeBytes(name, data), 30, reason), qPrintable(name));
        QVERIFY(!reason.empty());
    }

    // Build a valid 5-frame Mono8 SER in memory to mutate for edge cases.
    QByteArray valid5;
    {
        QBuffer buf(&valid5);
        QVERIFY(buf.open(QIODevice::ReadWrite));
        Frame f;
        f.width = 4; f.height = 4; f.format = PixelFormat::Mono8;
        f.data.assign(16, 42);
        SerWriter w(buf);
        QString err;
        QVERIFY(w.start(f, "test", err));
        for (int i = 0; i < 5; ++i)
        {
            f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000 + i};
            QVERIFY(w.append(f, err));
        }
        QVERIFY(w.finish(err));
    }

    // 2. Zero frames declared (header only, frameCount = 0) fails cleanly.
    {
        QByteArray zero = valid5.left(178);
        zero[38] = zero[39] = zero[40] = zero[41] = 0;
        SerReader reader;
        std::string reason;
        QVERIFY(!reader.open(writeBytes("zero.ser", zero), 30, reason));
        QVERIFY(!reason.empty());
    }

    // 3. Truncated mid-frame (header claims 5 frames = 178 + 80 bytes, file cut to 178 + 40).
    {
        QByteArray trunc = valid5.left(178 + 40);
        SerReader reader;
        std::string reason;
        const bool opened = reader.open(writeBytes("trunc.ser", trunc), 30, reason);
        if (opened)
        {
            // If reader tolerates partial recordings, it must clamp frameCount to complete frames
            // and never read past EOF.
            QVERIFY(reader.frameCount() <= 2);
            Frame out;
            out.data.resize(reader.frameBytes());
            for (int i = 0; i < reader.frameCount(); ++i)
                QVERIFY(reader.readFrame(i, out, reason));
            QVERIFY(!reader.readFrame(4, out, reason));
        }
        else
        {
            QVERIFY(!reason.empty());
        }
    }

    // 4. Non-monotonic / zeroed timestamp trailer does not crash or yield negative duration.
    {
        QByteArray badTs = valid5;
        const int trailerOff = 178 + 5 * 16;
        // Zero out 2nd timestamp and invert 4th timestamp behind 1st.
        for (int b = 0; b < 8; ++b) badTs[trailerOff + 8 + b] = 0;
        for (int b = 0; b < 8; ++b) badTs[trailerOff + 24 + b] = badTs[trailerOff + b];
        SerReader reader;
        std::string reason;
        QVERIFY2(reader.open(writeBytes("nonmono.ser", badTs), 30, reason), reason.c_str());
        QCOMPARE(reader.frameCount(), 5);
        Frame out;
        out.data.resize(reader.frameBytes());
        for (int i = 0; i < 5; ++i)
            QVERIFY2(reader.readFrame(i, out, reason), reason.c_str());
    }

    // 5. Odd Bayer dimensions (5x3 RGGB) open and read cleanly without out-of-bounds access.
    {
        QByteArray oddBayer;
        QBuffer buf(&oddBayer);
        QVERIFY(buf.open(QIODevice::ReadWrite));
        Frame f;
        f.width = 5; f.height = 3; f.format = PixelFormat::Mono8; f.bayer = BayerPattern::RGGB;
        f.data.assign(15, 77);
        SerWriter w(buf);
        QString err;
        QVERIFY(w.start(f, "odd bayer", err));
        QVERIFY(w.append(f, err));
        QVERIFY(w.finish(err));

        SerReader reader;
        std::string reason;
        QVERIFY2(reader.open(writeBytes("odd_bayer.ser", oddBayer), 30, reason), reason.c_str());
        QCOMPARE(reader.frameCount(), 1);
        Frame out;
        out.data.resize(reader.frameBytes());
        QVERIFY2(reader.readFrame(0, out, reason), reason.c_str());
        QCOMPARE(out.width, 5);
        QCOMPARE(out.height, 3);
        QCOMPARE(out.data.size(), size_t{15});
    }
}

void SerWriterTest::undatedFramesAnchorTrailerAndPreserveSourceIntervals()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("undated.ser");
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite | QIODevice::Truncate));

    const auto anchor = std::chrono::system_clock::time_point{} + std::chrono::seconds{1'796'472'000};
    Frame f;
    f.width = 4;
    f.height = 3;
    f.format = PixelFormat::Mono8;
    f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{125};
    f.timestampKnown = false;
    f.data.assign(12, 91);

    SerWriter writer(file);
    QString err;
    QVERIFY2(writer.start(f, "undated test", err, false, {}, anchor), qPrintable(err));
    QVERIFY2(writer.append(f, err), qPrintable(err));
    f.timestamp += std::chrono::milliseconds{125};
    f.data.assign(12, 123);
    QVERIFY2(writer.append(f, err), qPrintable(err));
    QCOMPARE(writer.frames(), size_t{2});
    QVERIFY2(writer.finish(err), qPrintable(err));
    file.close();

    QFile verify(path);
    QVERIFY(verify.open(QIODevice::ReadOnly));
    const QByteArray bytes = verify.readAll();
    // 178-byte header + 2 * 12 bytes of pixels + 2 * 8 bytes of trailer.
    QCOMPARE(bytes.size(), 178 + 24 + 16);
    QCOMPARE(word(bytes, 38, 4), uint64_t{2});
    QCOMPARE(QByteArray(bytes.constData() + 42), QByteArray("SeleneWatch;undated;layout=8L"));
    const uint64_t expectedStart = static_cast<uint64_t>(timeToSerTicks(anchor));
    QCOMPARE(word(bytes, 162, 8), expectedStart);
    QCOMPARE(word(bytes, 170, 8), expectedStart);
    QCOMPARE(word(bytes, 178 + 24, 8), expectedStart);
    QCOMPARE(word(bytes, 178 + 24 + 8, 8), static_cast<uint64_t>(timeToSerTicks(anchor + std::chrono::milliseconds{125})));

    SerReader reader;
    std::string readErr;
    QVERIFY2(reader.open(std::filesystem::path(path.toStdWString()), 30.0, readErr), readErr.c_str());
    QCOMPARE(reader.frameCount(), 2);
    QVERIFY(reader.hasFrameTimes());
    QCOMPARE(reader.frameTime(0), anchor);
    QCOMPARE(reader.relativeTimeOrigin(), anchor.time_since_epoch());
    QCOMPARE(reader.frameTime(1) - reader.frameTime(0), std::chrono::milliseconds{125});
    QVERIFY(!reader.startTime().has_value());
    QVERIFY(!reader.hasAbsoluteTime());
    Frame out;
    out.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(0, out, readErr), readErr.c_str());
    QCOMPARE(out.data[0], uint8_t{91});
    QVERIFY2(reader.readFrame(1, out, readErr), readErr.c_str());
    QCOMPARE(out.data[0], uint8_t{123});

    // Worst-case 40-byte Observer mark: TEST DATA + undated + 16H fits and round-trips.
    const QString testPath = dir.filePath("undated_test_16h.ser");
    QFile testFile(testPath);
    QVERIFY(testFile.open(QIODevice::ReadWrite | QIODevice::Truncate));
    Frame f16;
    f16.width = 2;
    f16.height = 2;
    f16.format = PixelFormat::Mono16;
    f16.significantBits = 16;
    f16.alignment = BitAlignment::High;
    f16.timestamp = std::chrono::system_clock::time_point{};
    f16.timestampKnown = false;
    f16.testSource = true;
    f16.data.assign(8, 0);
    SerWriter w16(testFile);
    QVERIFY2(w16.start(f16, "cam", err, true, {}, anchor), qPrintable(err));
    QVERIFY2(w16.append(f16, err), qPrintable(err));
    QVERIFY2(w16.finish(err), qPrintable(err));
    testFile.close();

    SerReader r16;
    QVERIFY2(r16.open(std::filesystem::path(testPath.toStdWString()), 30.0, readErr), readErr.c_str());
    QVERIFY(!r16.hasAbsoluteTime());
    QVERIFY(r16.hasFrameTimes());
    Frame out16;
    out16.data.resize(r16.frameBytes());
    QVERIFY2(r16.readFrame(0, out16, readErr), readErr.c_str());
    QVERIFY(out16.testSource);
    QCOMPARE(out16.significantBits, 16);
    QCOMPARE(out16.alignment, BitAlignment::High);
}

QTEST_GUILESS_MAIN(SerWriterTest)
#include "ser_writer_tests.moc"
