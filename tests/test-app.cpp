// SPDX-License-Identifier: GPL-3.0-or-later
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <QBuffer>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPointingDevice>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTouchEvent>
#include <QWindow>

#include <sqlite3.h>

#include "backbutton.h"
#include "tiles.h"
#include "trackitem.h"

namespace {

QByteArray png(QRgb color, int size = 256)
{
    QImage i(size, size, QImage::Format_RGB32);
    i.fill(color);
    QByteArray b;
    QBuffer f(&b);
    f.open(QIODevice::WriteOnly);
    i.save(&f, "PNG");
    return b;
}

void package(const QString &file, const QList<std::pair<TileId, QByteArray>> &tiles)
{
    sqlite3 *db;
    REQUIRE(sqlite3_open(qPrintable(file), &db) == SQLITE_OK);
    sqlite3_exec(db, "CREATE TABLE metadata (name TEXT, value TEXT);"
                     "INSERT INTO metadata VALUES ('minzoom','12'),('maxzoom','15'),('attribution','© Somebody');"
                     "CREATE TABLE tiles (zoom_level INTEGER, tile_column INTEGER, tile_row INTEGER, tile_data BLOB);",
                 nullptr, nullptr, nullptr);
    for (const auto &[id, data] : tiles) {
        sqlite3_stmt *s;
        sqlite3_prepare_v2(db, "INSERT INTO tiles VALUES (?,?,?,?)", -1, &s, nullptr);
        sqlite3_bind_int(s, 1, id.z);
        sqlite3_bind_int(s, 2, id.x);
        sqlite3_bind_int(s, 3, (1 << id.z) - 1 - id.y);
        sqlite3_bind_blob(s, 4, data.constData(), int(data.size()), SQLITE_TRANSIENT);
        sqlite3_step(s);
        sqlite3_finalize(s);
    }
    sqlite3_close(db);
}

void touch(QWindow &w, const QPointingDevice *device, QEvent::Type type, QPointF p)
{
    const QEventPoint::State state = type == QEvent::TouchBegin ? QEventPoint::Pressed
                                     : type == QEvent::TouchEnd ? QEventPoint::Released : QEventPoint::Updated;
    QTouchEvent e(type, device, Qt::NoModifier, { QEventPoint(0, state, p, p) });
    QCoreApplication::sendEvent(&w, &e);
}

} // namespace

TEST_CASE("maps: nothing there is no map")
{
    QTemporaryDir d;
    Maps none(d.filePath("no"), d.filePath("cache/t.mbtiles"));
    CHECK(!none.available());
    CHECK(none.image({ 14, 3, 3 }).isNull());

    QFile f(d.filePath("junk.mbtiles"));
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QByteArray(5000, 'x'));
    f.close();
    QFile(d.filePath("empty.mbtiles")).open(QIODevice::WriteOnly);
    Maps junk(d.path(), d.filePath("cache/t.mbtiles"));
    CHECK(!junk.available());
    CHECK(!QFile::exists(d.filePath("cache/t.mbtiles")));
}

TEST_CASE("maps: tiles, enlarged ones, and none")
{
    QTemporaryDir d;
    QImage quarters(256, 256, QImage::Format_RGB32);
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++)
            quarters.setPixel(x, y, x < 128 ? (y < 128 ? 0xffff0000 : 0xff00ff00) : 0xff0000ff);
    QByteArray b;
    QBuffer f(&b);
    f.open(QIODevice::WriteOnly);
    quarters.save(&f, "PNG");
    package(d.filePath("a b%.mbtiles"), { { { 14, 100, 200 }, b }, { { 14, 101, 200 }, "broken" } });
    package(d.filePath("z.mbtiles"), { { { 14, 101, 200 }, png(0xff123456) } });
    Maps m(d.path(), QString());
    REQUIRE(m.available());
    CHECK(m.minZoom() == 12);
    CHECK(m.maxZoom() == 15);
    CHECK(m.attribution() == QStringLiteral("© Somebody"));
    CHECK(m.image({ 14, 100, 200 }).size() == QSize(256, 256));
    CHECK(m.image({ 14, 100 + (1 << 14), 200 }).size() == QSize(256, 256));
    CHECK(m.image({ 15, 200, 400 }).pixel(100, 100) == 0xffff0000);
    CHECK(m.image({ 15, 200, 401 }).pixel(100, 100) == 0xff00ff00);
    CHECK(m.image({ 16, 403, 800 }).pixel(100, 100) == 0xff0000ff);
    CHECK(m.image({ 14, 101, 200 }).isNull());
    CHECK(m.image({ 13, 50, 100 }).isNull());
    CHECK(m.image({ 14, 100, -1 }).isNull());
    CHECK(m.image({ -1, 0, 0 }).isNull());
    CHECK(m.image({ 14, 100, 1 << 14 }).isNull());
}

TEST_CASE("maps: a tile server, only if it is named")
{
    QTemporaryDir d;
    Maps m(d.filePath("none"), d.filePath("cache/t.mbtiles"));
    for (const char *bad : { "", "ftp://x/{z}/{x}/{y}", "https://x/{z}/{x}.png", "file:///{z}/{x}/{y}" }) {
        m.setUrl(QString::fromLatin1(bad));
        CHECK(!m.available());
    }
    QTcpServer server;
    REQUIRE(server.listen(QHostAddress::LocalHost));
    QByteArrayList requests;
    QByteArray answer = png(0xff00aa00);
    int status = 200;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket *s = server.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
            requests << s->readAll();
            s->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nConnection: close\r\nContent-Length: "
                     + QByteArray::number(answer.size()) + "\r\n\r\n" + answer);
            s->disconnectFromHost();
        });
    });
    m.setUrl(QStringLiteral("http://127.0.0.1:%1/{z}/{x}/{y}.png").arg(server.serverPort()));
    REQUIRE(m.available());
    auto get = [&](TileId id) {
        QImage image;
        bool done = false;
        m.download(id, [&](const QImage &i) { image = i; done = true; });
        CHECK(QTest::qWaitFor([&] { return done; }, 5000));
        return image;
    };
    CHECK(get({ 15, 7, 9 }).pixel(1, 1) == 0xff00aa00);
    CHECK(requests.constLast().startsWith("GET /15/7/9.png"));
    CHECK(requests.constLast().contains("User-Agent: asteroid-ride"));
    CHECK(m.image({ 15, 7, 9 }).pixel(1, 1) == 0xff00aa00); // kept
    answer = "not an image";
    CHECK(get({ 15, 8, 9 }).isNull());
    CHECK(m.image({ 15, 8, 9 }).isNull());
    status = 404;
    CHECK(get({ 15, 9, 9 }).isNull());
    status = 500;
    CHECK(get({ 15, 10, 9 }).isNull());
    const auto n = requests.size();
    CHECK(get({ 15, 11, 9 }).isNull()); // not so soon after an error
    CHECK(requests.size() == n);
    m.setUrl(QString());
    CHECK(!m.available());

    auto cache = MbTiles::open(d.filePath("cache/t.mbtiles"), true);
    for (int i = 0; i < 151; i++)
        cache->store({ 12, i, 0 }, answer, 20);
    int kept = 0;
    for (int i = 0; i < 151; i++)
        kept += !cache->tile({ 12, i, 0 }).isEmpty();
    CHECK(kept == 20);
}

TEST_CASE("button: the launcher's swipe and nothing else")
{
    QWindow w;
    w.resize(450, 450);
    BackButton button(&w);
    QSignalSpy pressed(&button, &BackButton::pressed);
    const QPointingDevice device(QStringLiteral("t"), 1, QInputDevice::DeviceType::TouchScreen,
                                 QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 5, 0);
    auto swipe = [&](double x0, double y0, double dx, double dy, int moves, int skip = 1) {
        touch(w, &device, QEvent::TouchBegin, { x0, y0 });
        for (int i = skip; i <= moves; i += skip)
            touch(w, &device, QEvent::TouchUpdate, { x0 + dx * i, y0 + dy * i });
        touch(w, &device, QEvent::TouchEnd, { x0 + dx * moves, y0 + dy * moves });
    };
    swipe(1, 225, 45, 0, 7);
    CHECK(pressed.size() == 1);
    swipe(1, 225, 45, 0, 8, 2); // compressed
    CHECK(pressed.size() == 2);
    swipe(1, 225, 45, 0.3, 8); // a finger's
    swipe(1, 226, 45, 0, 8);
    swipe(3, 225, 45, 0, 8);
    swipe(1, 225, 41, 0, 8);
    swipe(1, 225, 45, 0, 3);
    swipe(1, 225, 0, 0, 0);
    swipe(361, 225, -45, 0, 8);
    CHECK(pressed.size() == 2);
    swipe(1, 225, 45, 0, 7);
    CHECK(pressed.size() == 3);
}

TEST_CASE("track: answers that fit together")
{
    TrackItem t;
    const QVariantMap first{ { "lat", 52.0 }, { "lon", 17.0 }, { "count", 2 }, { "points", QVariantList{ 0, 0, 100, 100 } } };
    CHECK(t.append(first, 0));
    CHECK(t.count() == 2);
    CHECK(!t.append(first, 1)); // late
    CHECK(t.append({ { "lat", 52.0 }, { "lon", 17.0 }, { "count", 3 }, { "points", QVariantList{ 200, 200 } } }, 2));
    CHECK(!t.append({ { "lat", 52.0 }, { "lon", 17.0 }, { "count", 2 }, { "points", QVariantList{} } }, 3)); // halved
    CHECK(!t.append({ { "lat", 51.0 }, { "lon", 17.0 }, { "count", 4 }, { "points", QVariantList{ 1, 1 } } }, 3));
    CHECK(t.count() == 3);
    t.clear();
    CHECK(t.count() == 0);
    const QPointF p = Mercator::project(0, 0);
    CHECK(p.x() == doctest::Approx(0.5));
    CHECK(p.y() == doctest::Approx(0.5));
}

TEST_CASE("bench: a screen of tiles of a package" * doctest::skip(!qEnvironmentVariableIsSet("RIDE_MAPS")))
{
    Maps m(qEnvironmentVariable("RIDE_MAPS"), QString());
    for (int z : { 13, 14, 15, 16, 17 }) {
        const QPointF p = Mercator::project(52.4064, 16.9252) * std::exp2(z);
        QElapsedTimer t;
        t.start();
        int n = 0;
        for (int y = -2; y <= 2; y++)
            for (int x = -2; x <= 2; x++)
                n += !m.image({ z, int(p.x()) + x, int(p.y()) + y }).isNull();
        MESSAGE("zoom " << z << ": " << n << " tiles, " << t.nsecsElapsed() / 1e6 / 25 << " ms each");
    }
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    doctest::Context c(argc, argv);
    return c.run();
}
