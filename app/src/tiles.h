// SPDX-License-Identifier: GPL-3.0-or-later
//
// Map tiles: from the packages in ~/Maps, MBTiles files that tools/map makes,
// and, only if the user's settings name a tile server, from there. Without
// either there is no map, and nothing else misses it.
#pragma once

#include <QByteArray>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QQuickAsyncImageProvider>
#include <QString>
#include <QThreadPool>

#include <functional>
#include <memory>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

struct TileId {
    int z = 0, x = 0, y = 0; // y from the north
};

class MbTiles
{
public:
    static std::unique_ptr<MbTiles> open(const QString &file, bool writable = false);
    ~MbTiles();
    QByteArray tile(TileId id);
    void store(TileId id, const QByteArray &data, int limit);
    QString metadata(const char *name);

private:
    MbTiles() = default;
    sqlite3 *m_db = nullptr;
    sqlite3_stmt *m_get = nullptr;
    QMutex m_mutex;
    int m_stored = 0;
};

// What the image provider and QML share
class Maps : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int minZoom READ minZoom NOTIFY changed)
    Q_PROPERTY(int maxZoom READ maxZoom NOTIFY changed)
    Q_PROPERTY(QString attribution READ attribution NOTIFY changed)
    Q_PROPERTY(QString url READ url WRITE setUrl NOTIFY changed)

public:
    Maps(const QString &packages, const QString &cache, QObject *parent = nullptr);

    bool available() const { return !m_packages.empty() || !m_url.isEmpty(); }
    int minZoom() const { return m_url.isEmpty() ? m_minZoom : 10; }
    int maxZoom() const { return m_url.isEmpty() ? m_maxZoom : 17; }
    QString attribution() const { return m_attribution; }
    QString url() const { return m_url; }
    void setUrl(const QString &url);

    // In any thread. The tile, or the part of one of a lower zoom, enlarged.
    QImage image(TileId id);
    // In this object's thread
    void download(TileId id, const std::function<void(const QImage &)> &done);

Q_SIGNALS:
    void changed();

private:
    std::vector<std::unique_ptr<MbTiles>> m_packages;
    std::unique_ptr<MbTiles> m_cache;
    QString m_cacheFile, m_url, m_attribution;
    int m_minZoom = 12, m_maxZoom = 16;
    QNetworkAccessManager *m_network = nullptr;
    int m_running = 0;
    qint64 m_failedAt = 0;
};

// image://map/<zoom>/<x>/<y>
class MapProvider : public QQuickAsyncImageProvider
{
public:
    explicit MapProvider(Maps *maps);
    ~MapProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &) override;

private:
    Maps *m_maps;
    QThreadPool m_pool;
};
