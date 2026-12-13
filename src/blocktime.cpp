#include "blocktime.h"
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSet>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>
#include <array>
#include <utility>

namespace {
constexpr qint64 genesis = 1231006505;
constexpr int responseLimit = 4096;
constexpr int cooldown = 60000;
constexpr auto preference = "timestamps/mode";

int parseHeight(const QByteArray &body, qint64 requested) {
    if (body.size() > responseLimit) return -1;
    const auto json = QJsonDocument::fromJson(body).object();
    const auto value = json["timestamp"];
    auto timestamp = value.toInteger(-1);
    if (value.isString()) {
        bool numeric;
        timestamp = value.toString().toLongLong(&numeric);
        if (!numeric) {
            const auto time = QDateTime::fromString(value.toString(), Qt::ISODate);
            if (!time.isValid() || time.timeSpec() == Qt::LocalTime) return -1;
            timestamp = time.toSecsSinceEpoch();
        }
    }
    if (timestamp < genesis || timestamp > requested) return -1;
    return json["height"].toInt(-1);
}
}

// SQLite and HTTP stay on one worker. Reading the local mappings for newly
// visible notes doesn't have to wait for an outstanding network lookup.
class BlockTimeWorker : public QObject {
    Q_OBJECT
public:
    BlockTimeWorker() {
        clock.start();
        retry.setSingleShot(true);
        connect(&retry, &QTimer::timeout, this, &BlockTimeWorker::pump);
    }

    ~BlockTimeWorker() override {
        cancel();
        if (database.isValid()) {
            const auto name = database.connectionName();
            database = {};
            QSqlDatabase::removeDatabase(name);
        }
    }

    void request(const QSet<qint64> &wanted) {
        if (reply && !wanted.contains(current)) cancel();
        pending.intersect(wanted);
        if (!wanted.isEmpty()) openDatabase();
        QHash<qint64, int> cached;
        const auto now = QDateTime::currentSecsSinceEpoch();
        for (auto seconds : wanted) {
            if (seconds < genesis || seconds > now || pending.contains(seconds)) continue;
            if (database.isOpen()) {
                QSqlQuery query(database);
                query.prepare("SELECT height FROM blocktime WHERE timestamp = ?");
                query.addBindValue(seconds);
                if (query.exec() && query.next()) {
                    bool ok;
                    const int height = query.value(0).toInt(&ok);
                    if (ok && height >= 0) {
                        cached.insert(seconds, height);
                        continue;
                    }
                }
            }
            pending.insert(seconds);
        }
        if (!cached.isEmpty()) emit resolved(cached);
        pump();
    }

signals:
    void resolved(QHash<qint64, int> values);

private:
    void openDatabase() {
        if (database.isOpen()) return;
        const auto root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        const auto file = root + "/blocktime.db";
        if (!QDir::isAbsolutePath(root) || QFileInfo(root).isSymLink() || QFileInfo(file).isSymLink()
            || !QDir().mkpath(root)) return;
        if (!database.isValid()) {
            database = QSqlDatabase::addDatabase("QSQLITE", "blocktime");
            database.setDatabaseName(file);
            database.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1000");
        }
        if (!database.open()) return;
        QSqlQuery query(database);
        if (!query.exec("CREATE TABLE IF NOT EXISTS blocktime ("
                        "timestamp INTEGER PRIMARY KEY, height INTEGER NOT NULL CHECK (height >= 0))"))
            database.close();
    }

    void cancel() {
        if (auto *old = std::exchange(reply, nullptr)) {
            old->disconnect(this);
            old->abort();
            old->deleteLater();
        }
    }

    void pump() {
        retry.stop();
        if (pending.isEmpty() || reply || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return;
        // An unavailable provider gets a single cooldown across all visible notes.
        const auto now = clock.elapsed();
        qint64 wait = cooldown;
        for (auto &provider : providers) {
            if (provider.retryAt > now) {
                wait = qMin(wait, provider.retryAt - now);
                continue;
            }
            if (!network) network = new QNetworkAccessManager(this);
            current = *pending.cbegin();
            const auto url = provider.url + "/api/v1/mining/blocks/timestamp/" + QString::number(current);
            QNetworkRequest request{QUrl(url)};
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
            request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
            reply = network->get(request);
            reply->setReadBufferSize(responseLimit + 1);
            QTimer::singleShot(8000, reply, &QNetworkReply::abort);
            connect(reply, &QNetworkReply::readyRead, this, [this] {
                if (reply->bytesAvailable() > responseLimit) reply->abort();
            });
            connect(reply, &QNetworkReply::finished, this, [this, &provider] {
                auto *done = std::exchange(reply, nullptr);
                done->deleteLater();
                const bool ok = done->error() == QNetworkReply::NoError
                    && done->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
                const int height = ok ? parseHeight(done->read(responseLimit + 1), current) : -1;
                if (height < 0) {
                    provider.retryAt = clock.elapsed() + cooldown;
                } else {
                    pending.remove(current);
                    // Match Android's best-effort persistence on read-only disks.
                    if (database.isOpen()) {
                        QSqlQuery insert(database);
                        insert.prepare("INSERT OR IGNORE INTO blocktime(timestamp,height) VALUES (?,?)");
                        insert.addBindValue(current);
                        insert.addBindValue(height);
                        insert.exec();
                    }
                    emit resolved({{current, height}});
                }
                pump();
            });
            return;
        }
        retry.start(int(wait));
    }

    struct Provider { QString url; qint64 retryAt = 0; };
    std::array<Provider, 2> providers{{{"https://mempool.space"}, {"https://mempool.emzy.de"}}};
    QElapsedTimer clock;
    QTimer retry{this};
    QSqlDatabase database;
    QNetworkAccessManager *network = nullptr;
    QNetworkReply *reply = nullptr;
    QSet<qint64> pending;
    qint64 current = 0;
};

BlockTime::BlockTime(QObject *parent) : QObject(parent), worker(new BlockTimeWorker) {
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &BlockTimeWorker::resolved, this, [this](const QHash<qint64, int> &values) {
        for (auto it = values.cbegin(); it != values.cend(); ++it)
            heights.insert(it.key(), new int(it.value()));
        emit heightsChanged();
    });
    thread.start();
    QMetaObject::invokeMethod(worker, [this] {
        const auto saved = QSettings("dergigi", "feather-desktop").value(preference, 2).toInt();
        QMetaObject::invokeMethod(this, [this, saved] {
            if (changedLocally || saved < 0 || saved > 2 || saved == format) return;
            format = saved;
            emit modeChanged();
            updateRequests();
        });
    });
}

BlockTime::~BlockTime() {
    // Drain queued preference writes before the event loop exits.
    QMetaObject::invokeMethod(worker, [this] { worker->request({}); }, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

void BlockTime::cycle() {
    changedLocally = true;
    format = (format + 1) % 3;
    QMetaObject::invokeMethod(worker, [value = format] {
        QSettings("dergigi", "feather-desktop").setValue(preference, value);
    });
    emit modeChanged();
    updateRequests();
}

int BlockTime::height(qint64 seconds) const {
    const auto *value = heights.object(seconds);
    return value ? *value : -1;
}

void BlockTime::setActive(bool value) {
    if (active == value) return;
    active = value;
    updateRequests();
}

void BlockTime::watch(QObject *token, qint64 seconds) {
    if (!token || visible.value(token) == seconds) return;
    if (seconds <= 0) return forget(token);
    connect(token, &QObject::destroyed, this, &BlockTime::forget, Qt::UniqueConnection);
    visible.insert(token, seconds);
    updateRequests();
}

void BlockTime::forget(QObject *token) {
    if (visible.remove(token)) updateRequests();
}

void BlockTime::updateRequests() {
    // Coalesce a whole viewport change and share work between duplicate notes.
    if (queued) return;
    queued = true;
    QTimer::singleShot(0, this, [this] {
        queued = false;
        QSet<qint64> wanted;
        if (active && format == 1) {
            for (auto seconds : std::as_const(visible))
                if (!heights.contains(seconds)) wanted.insert(seconds);
        }
        QMetaObject::invokeMethod(worker, [io = worker, wanted] { io->request(wanted); });
    });
}

#include "blocktime.moc"
