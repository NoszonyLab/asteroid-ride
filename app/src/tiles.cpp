// SPDX-License-Identifier: GPL-3.0-or-later
#include "tiles.h"

#include <QDateTime>
#include <QDir>
#include <QImage>
#include <QNetworkReply>
#include <QRunnable>

#include <sqlite3.h>

#include <algorithm>
#include <atomic>

namespace {
const int kTile = 256;
const int kOverzoom = 3;           // levels a tile is enlarged for
const int kMaxDownload = 512 << 10; // bytes of a tile
const int kCacheTiles = 3000;
const int kMaxRunning = 2;
const qint64 kRetry = 60000; // ms, after an error
}

std::unique_ptr<MbTiles> MbTiles::open(const QString &file, bool writable)
{
    std::unique_ptr<MbTiles> t(new MbTiles);
    const QByteArray uri = writable ? QFile::encodeName(file)
                                    : QByteArray("file:") + QUrl::toPercentEncoding(file, "/") + "?immutable=1";
    const int flags = writable ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY | SQLITE_OPEN_URI;
    if (sqlite3_open_v2(uri.constData(), &t->m_db, flags | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK) {
        qWarning("map: %s: %s", qPrintable(file), sqlite3_errmsg(t->m_db));
        return nullptr;
    }
    sqlite3_exec(t->m_db, "PRAGMA cache_size = -512", nullptr, nullptr, nullptr);
    if (writable)
        sqlite3_exec(t->m_db,
                     "PRAGMA journal_mode = TRUNCATE; PRAGMA synchronous = OFF;"
                     "CREATE TABLE IF NOT EXISTS tiles (zoom_level INTEGER, tile_column INTEGER, tile_row INTEGER,"
                     " tile_data BLOB, time INTEGER, PRIMARY KEY (zoom_level, tile_column, tile_row))",
                     nullptr, nullptr, nullptr);
    if (sqlite3_prepare_v2(t->m_db,
                           "SELECT tile_data FROM tiles WHERE zoom_level = ? AND tile_column = ? AND tile_row = ?", -1,
                           &t->m_get, nullptr) != SQLITE_OK) {
        qWarning("map: %s: %s", qPrintable(file), sqlite3_errmsg(t->m_db));
        return nullptr;
    }
    return t;
}

MbTiles::~MbTiles()
{
    sqlite3_finalize(m_get);
    sqlite3_close(m_db);
}

QByteArray MbTiles::tile(TileId id)
{
    QMutexLocker lock(&m_mutex);
    sqlite3_bind_int(m_get, 1, id.z);
    sqlite3_bind_int(m_get, 2, id.x);
    sqlite3_bind_int(m_get, 3, (1 << id.z) - 1 - id.y);
    QByteArray data;
    if (sqlite3_step(m_get) == SQLITE_ROW)
        data = QByteArray(static_cast<const char *>(sqlite3_column_blob(m_get, 0)), sqlite3_column_bytes(m_get, 0));
    sqlite3_reset(m_get);
    return data;
}

void MbTiles::store(TileId id, const QByteArray &data, int limit)
{
    QMutexLocker lock(&m_mutex);
    sqlite3_stmt *s = nullptr;
    sqlite3_prepare_v2(m_db, "INSERT OR REPLACE INTO tiles VALUES (?, ?, ?, ?, ?)", -1, &s, nullptr);
    sqlite3_bind_int(s, 1, id.z);
    sqlite3_bind_int(s, 2, id.x);
    sqlite3_bind_int(s, 3, (1 << id.z) - 1 - id.y);
    sqlite3_bind_blob(s, 4, data.constData(), int(data.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(s, 5, QDateTime::currentSecsSinceEpoch());
    sqlite3_step(s);
    sqlite3_finalize(s);
    if (m_stored++ % 50 == 0) {
        sqlite3_prepare_v2(m_db, "DELETE FROM tiles WHERE rowid IN (SELECT rowid FROM tiles ORDER BY time DESC, rowid DESC"
                                 " LIMIT -1 OFFSET ?)", -1, &s, nullptr);
        sqlite3_bind_int(s, 1, limit);
        sqlite3_step(s);
        sqlite3_finalize(s);
    }
}

QString MbTiles::metadata(const char *name)
{
    QMutexLocker lock(&m_mutex);
    sqlite3_stmt *s = nullptr;
    QString value;
    if (sqlite3_prepare_v2(m_db, "SELECT value FROM metadata WHERE name = ?", -1, &s, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(s, 1, name, -1, SQLITE_STATIC);
        if (sqlite3_step(s) == SQLITE_ROW)
            value = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s, 0)));
    }
    sqlite3_finalize(s);
    return value;
}

Maps::Maps(const QString &packages, const QString &cache, QObject *parent)
    : QObject(parent)
    , m_cacheFile(cache)
{
    const QDir dir(packages);
    const QStringList files = dir.entryList({ QStringLiteral("*.mbtiles") }, QDir::Files, QDir::Name);
    QStringList attributions;
    for (const QString &f : files) {
        auto p = MbTiles::open(dir.filePath(f));
        if (!p)
            continue;
        const QString low = p->metadata("minzoom"), high = p->metadata("maxzoom"), by = p->metadata("attribution");
        if (!low.isEmpty() && !high.isEmpty()) {
            m_minZoom = m_packages.empty() ? low.toInt() : std::min(m_minZoom, low.toInt());
            m_maxZoom = m_packages.empty() ? high.toInt() : std::max(m_maxZoom, high.toInt());
        }
        if (!by.isEmpty() && !attributions.contains(by))
            attributions << by;
        m_packages.push_back(std::move(p));
    }
    m_attribution = attributions.isEmpty() ? QStringLiteral("© OpenStreetMap contributors")
                                           : attributions.join(QStringLiteral(", "));
}

void Maps::setUrl(const QString &url)
{
    const bool good = (url.startsWith(QLatin1String("https://")) || url.startsWith(QLatin1String("http://")))
                      && url.contains(QLatin1String("{z}")) && url.contains(QLatin1String("{x}"))
                      && url.contains(QLatin1String("{y}"));
    const QString next = good ? url : QString();
    if (next == m_url)
        return;
    m_url = next;
    if (!m_url.isEmpty() && !m_cache) {
        QDir().mkpath(QFileInfo(m_cacheFile).path());
        m_cache = MbTiles::open(m_cacheFile, true);
        m_network = new QNetworkAccessManager(this);
    }
    Q_EMIT changed();
}

QImage Maps::image(TileId id)
{
    if (id.z < 0 || id.z > 20 || id.y < 0 || id.y >= 1 << id.z)
        return {};
    id.x &= (1 << id.z) - 1;
    for (int up = 0; up <= std::min(kOverzoom, id.z); up++) {
        const TileId t{ id.z - up, id.x >> up, id.y >> up };
        QByteArray data;
        for (const auto &p : m_packages) {
            data = p->tile(t);
            if (!data.isEmpty())
                break;
        }
        if (data.isEmpty() && m_cache)
            data = m_cache->tile(t);
        QImage image;
        if (data.isEmpty() || !image.loadFromData(data))
            continue;
        if (up) {
            const int size = image.width() >> up, mask = (1 << up) - 1;
            image = image.copy((id.x & mask) * size, (id.y & mask) * size, size, size)
                        .scaled(kTile, kTile, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        return image.convertToFormat(QImage::Format_RGB32);
    }
    return {};
}

void Maps::download(TileId id, const std::function<void(const QImage &)> &done)
{
    // A map that is looked at asks for a few tiles; whatever asks for more, or
    // while there is no network, gets none.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_url.isEmpty() || id.y < 0 || id.y >= 1 << id.z || now - m_failedAt < kRetry || m_running >= kMaxRunning * 8) {
        done({});
        return;
    }
    id.x &= (1 << id.z) - 1;
    QString url = m_url;
    url.replace(QLatin1String("{z}"), QString::number(id.z)).replace(QLatin1String("{x}"), QString::number(id.x))
        .replace(QLatin1String("{y}"), QString::number(id.y));
    QNetworkRequest request{ QUrl(url) };
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("asteroid-ride/0.1"));
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network->get(request);
    m_running++;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) {
        if (got > kMaxDownload)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, done] {
        reply->deleteLater();
        m_running--;
        QImage image;
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray data = reply->readAll();
            if (image.loadFromData(data) && image.width() <= 1024 && image.height() <= 1024) {
                m_cache->store(id, data, kCacheTiles);
                image = image.convertToFormat(QImage::Format_RGB32);
            } else {
                image = {};
            }
        } else if (reply->error() != QNetworkReply::ContentNotFoundError) {
            m_failedAt = QDateTime::currentMSecsSinceEpoch();
            qWarning("map: %s", qPrintable(reply->errorString()));
        }
        done(image);
    });
}

namespace {

class Response : public QQuickImageResponse
{
public:
    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }
    void cancel() override { m_cancelled = true; } // the tile is out of sight already
    bool cancelled() const { return m_cancelled; }
    void finish(const QImage &image)
    {
        m_image = image;
        if (m_image.isNull()) { // nothing here is not an error
            m_image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
            m_image.fill(Qt::transparent);
        }
        Q_EMIT finished();
    }

private:
    QImage m_image;
    std::atomic_bool m_cancelled{false};
};

} // namespace

MapProvider::MapProvider(Maps *maps)
    : m_maps(maps)
{
    m_pool.setMaxThreadCount(2);
}

MapProvider::~MapProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *MapProvider::requestImageResponse(const QString &id, const QSize &)
{
    const QStringList parts = id.split(QLatin1Char('/'));
    TileId t;
    if (parts.size() == 3)
        t = { parts[0].toInt(), parts[1].toInt(), parts[2].toInt() };
    else
        t.z = -1;
    auto *response = new Response;
    Maps *maps = m_maps;
    m_pool.start([response, maps, t] {
        const QImage image = response->cancelled() ? QImage() : maps->image(t);
        if (!image.isNull() || response->cancelled() || maps->url().isEmpty()) {
            response->finish(image);
            return;
        }
        QMetaObject::invokeMethod(maps, [response, maps, t] {
            maps->download(t, [response](const QImage &image) { response->finish(image); });
        });
    });
    return response;
}
