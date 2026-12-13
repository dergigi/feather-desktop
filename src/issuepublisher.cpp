#include "issuepublisher.h"
#include "accountbridge.h"
#include "issues.h"
#include "publisher.h"
#include "relayplan.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSqlQuery>
#include <QUuid>

QString IssuePublisher::keyFor(const QString &repository, const QString &type) const {
    if (!Issues::valid(repository) || (type != "bug" && type != "feature" && type != "crash")) return {};
    if (type == "crash") return crashId.isEmpty() ? QString() : "crash/" + crashId + "/" + repository;
    return type + "/" + repository;
}

namespace {
bool validText(const QString &title, const QString &body) {
    return title.size() <= 160 && body.size() <= 40000 && title.isValidUtf16() && body.isValidUtf16();
}

bool hasSecret(const QString &text) {
    static const QRegularExpression pattern(
        R"((?:nsec|ncryptsec|nbunksec)1[a-z0-9]{20,}|(?:bunker|nostr\+?walletconnect|nostrconnect)://)",
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(text).hasMatch();
}

QList<QUrl> destinations(const QString &repository, const QStringList &hints) {
    if (repository == Issues::feather()) return Issues::grasp().mid(0, 2);
    // Never send another repository's issue to Feather's relays by default.
    QJsonArray routes;
    for (const auto &hint : hints.mid(0, 12)) routes.append(QJsonArray{"r", hint, "write"});
    return RelayPlan::parse(routes).write.mid(0, 2);
}
}

IssuePublisher::IssuePublisher(AccountBridge *helper, const QString &id)
    : crashId(id), bridge(helper), publisher(new Publisher(this)) {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] {
        fail(tr("The signer didn’t answer. Your issue draft is saved."));
    });
    connect(bridge, &AccountBridge::result, this, [this](const QVariantMap &data) {
        if (!ticket.isEmpty() && data.contains("issue")) signedIssue(data.value("issue").toMap());
    });
    connect(publisher, &Publisher::accepted, this, [this](const QString &id, const QUrl &relay) {
        if (!sending || issue.id != id) return;
        // A newer edit in another window must survive this acknowledgement.
        QSqlQuery clear(db);
        clear.prepare("DELETE FROM drafts WHERE k=? AND title=? AND body=?");
        clear.addBindValue(draftKey);
        clear.addBindValue(subject);
        clear.addBindValue(text);
        clear.exec();
        const auto link = Issues::link(issue, relay);
        const auto event = issue.raw.toVariantMap();
        cancel();
        emit published(event, relay);
        emit sent(link);
    });
    connect(publisher, &Publisher::finished, this, [this](const QString &id, bool ok) {
        if (!ok && sending && issue.id == id)
            fail(tr("No relay confirmed the issue. Send again to retry the same signed issue."));
    });
}

IssuePublisher::~IssuePublisher() {
    cancel();
    close();
}

void IssuePublisher::session(QString key) {
    if (key == owner) return;
    if (!owner.isEmpty()) emit sessionEnding();
    cancel();
    close();
    owner = Nostr::isId(key) ? key : QString();
}

void IssuePublisher::close() {
    const auto name = db.connectionName();
    db.close();
    db = {};
    if (!name.isEmpty()) QSqlDatabase::removeDatabase(name);
    path.clear();
}

bool IssuePublisher::open() {
    if (db.isOpen()) return true;
    if (owner.isEmpty()) return false;
    const auto location = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (location.isEmpty()) return false;
    const auto folder = QDir(location).filePath("issues");
    if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) ||
        !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return false;
    path = QDir(folder).filePath(owner + ".sqlite");
    if (QFileInfo(path).isSymLink()) return false;
    db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=50");
    if (!db.open() || !QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner)) {
        close();
        return false;
    }
    for (const auto *sql : {
        "PRAGMA trusted_schema=OFF",
        "PRAGMA secure_delete=ON",
        "CREATE TABLE IF NOT EXISTS drafts(k TEXT PRIMARY KEY, title TEXT, body TEXT, build TEXT)",
        "CREATE TABLE IF NOT EXISTS signedIssues(k TEXT PRIMARY KEY, raw BLOB)",
        "CREATE TRIGGER IF NOT EXISTS trimDrafts AFTER INSERT ON drafts BEGIN "
        "DELETE FROM drafts WHERE rowid IN (SELECT rowid FROM drafts ORDER BY rowid DESC LIMIT -1 OFFSET 32); END",
        "CREATE TRIGGER IF NOT EXISTS trimIssues AFTER INSERT ON signedIssues BEGIN "
        "DELETE FROM signedIssues WHERE rowid IN (SELECT rowid FROM signedIssues ORDER BY rowid DESC LIMIT -1 OFFSET 16); END"
    }) {
        if (!QSqlQuery(db).exec(sql)) {
            close();
            return false;
        }
    }
    return true;
}

QVariantMap IssuePublisher::load(QString repository, QString type) {
    const auto key = keyFor(repository.isEmpty() ? Issues::feather() : repository, type);
    const QVariantMap failure{{"error", tr("Couldn’t open the local issue draft.")}};
    if (key.isEmpty() || !open()) return failure;
    QSqlQuery get(db);
    if (!get.prepare("SELECT title,body FROM drafts WHERE k=?")) return failure;
    get.addBindValue(key);
    if (!get.exec()) return failure;
    if (!get.next()) return {{"title", ""}, {"body", ""}};
    const auto title = get.value(0).toString(), body = get.value(1).toString();
    if (!validText(title, body)) return failure;
    return {{"title", title}, {"body", body}};
}

bool IssuePublisher::save(QString repository, QString type, QString title, QString body) {
    const auto key = keyFor(repository.isEmpty() ? Issues::feather() : repository, type);
    if (key.isEmpty() || !validText(title, body) || hasSecret(title) || hasSecret(body) || !open()) return false;
    QSqlQuery put(db);
    if (title.isEmpty() && body.isEmpty()) {
        put.prepare("DELETE FROM drafts WHERE k=?");
        put.addBindValue(key);
    } else {
        // Keep the build line stable across upgrades when retrying a draft.
        put.prepare("INSERT OR REPLACE INTO drafts VALUES (?,?,?,"
                    "coalesce((SELECT build FROM drafts WHERE k=? AND title=? AND body=?),?))");
        for (int i = 0; i < 2; ++i) {
            put.addBindValue(key);
            put.addBindValue(title);
            put.addBindValue(body);
        }
        put.addBindValue(QCoreApplication::applicationVersion());
    }
    return put.exec();
}

void IssuePublisher::send(QString repository, QString type, QString title, QString body, QStringList relays) {
    if (sending || bridge->preview()) return;
    if (owner.isEmpty()) return fail(tr("Connect your signer before sending an issue."));
    if (repository.isEmpty()) repository = Issues::feather();
    if (hasSecret(title) || hasSecret(body))
        return fail(tr("Remove private keys and connection links before sending."));
    if (!save(repository, type, title, body))
        return fail(tr("Couldn’t save the issue draft. Check available disk space."));
    if (title.trimmed().isEmpty() || body.trimmed().isEmpty())
        return fail(tr("Add a title and details before sending."));
    writers = destinations(repository, relays);
    if (writers.isEmpty())
        return fail(tr("This repository has no usable issue relay. Your draft is saved."));

    sending = std::make_unique<QLockFile>(path + ".send.lock");
    sending->setStaleLockTime(0);
    if (!sending->tryLock(0)) return fail(tr("Another Feather window is sending an issue."));
    draftKey = keyFor(repository, type);
    subject = title;
    text = body;
    content = body;
    while (!content.isEmpty() && content.back().isSpace()) content.chop(1);
    if (repository == Issues::feather() && type != "crash") {
        QSqlQuery get(db);
        get.prepare("SELECT build FROM drafts WHERE k=? AND title=? AND body=?");
        get.addBindValue(draftKey);
        get.addBindValue(title);
        get.addBindValue(body);
        static const QRegularExpression version(R"(\A[0-9]+\.[0-9]+\.[0-9]+\z)");
        if (!get.exec() || !get.next() || !version.match(get.value(0).toString()).hasMatch())
            return fail(tr("Couldn’t confirm the saved draft. Reopen the issue and try again."));
        content += "\n\n---\nFeather Desktop " + get.value(0).toString();
    }
    if (content.toUtf8().size() > 55000)
        return fail(tr("The issue is too long. Shorten the details and try again."));

    const auto relay = writers.first().toString(QUrl::FullyEncoded);
    tags = {QJsonArray{"a", repository, relay}, QJsonArray{"p", repository.section(':', 1, 1)},
            QJsonArray{"subject", title.trimmed()}, QJsonArray{"t", type == "feature" ? "enhancement" : "bug"},
            QJsonArray{"client", "Feather Desktop"}};
    if (type == "crash") tags.append(QJsonArray{"t", "crash"});

    QSqlQuery saved(db);
    saved.prepare("SELECT raw FROM signedIssues WHERE k=?");
    saved.addBindValue(draftKey);
    if (!saved.exec()) return fail(tr("Couldn’t check for a previously signed issue."));
    if (saved.next()) {
        const auto raw = saved.value(0).toByteArray();
        const auto previous = Nostr::verify(QJsonDocument::fromJson(raw).object());
        if (previous.kind != 1621 || previous.author != owner)
            return fail(tr("Couldn’t verify the previously signed issue."));
        // Repository hints may have changed since the first attempt. Only
        // the embedded routing hint may differ for an otherwise exact retry.
        auto priorTags = previous.raw["tags"].toArray();
        const auto route = priorTags.at(0).toArray();
        if (route.size() == 3 && route.at(0) == "a" && route.at(1) == repository) priorTags[0] = tags.at(0);
        if (previous.text == content && priorTags == tags) {
            issue = previous;
            return publish();
        }
    }
    ticket = QUuid::createUuid().toString();
    created = QDateTime::currentSecsSinceEpoch();
    timeout.start(180000);
    bridge->send({{"action", "signIssue"}, {"owner", owner}, {"ticket", ticket}, {"repository", repository},
                  {"type", type}, {"title", title.trimmed()}, {"content", content}, {"relay", relay}, {"created", created}});
    emit progress("signing");
}

void IssuePublisher::signedIssue(const QVariantMap &data) {
    if (data.value("ticket").toString() != ticket || !sending) return;
    ticket.clear();
    timeout.stop();
    if (!data.contains("event")) return fail(data.value("error").toString());
    const auto response = QJsonObject::fromVariantMap(data.value("event").toMap());
    QJsonObject raw;
    for (const auto *key : {"id", "pubkey", "sig", "created_at", "kind", "tags", "content"}) raw.insert(key, response[key]);
    issue = Nostr::verify(raw);
    if (issue.kind != 1621 || issue.author != owner || issue.time != created ||
        issue.text != content || raw["tags"].toArray() != tags)
        return fail(tr("The signer returned a different or invalid issue."));
    QSqlQuery put(db);
    put.prepare("INSERT OR REPLACE INTO signedIssues VALUES (?,?)");
    put.addBindValue(draftKey);
    put.addBindValue(QJsonDocument(raw).toJson(QJsonDocument::Compact));
    if (!put.exec()) return fail(tr("Couldn’t save the signed issue for retry."));
    publish();
}

void IssuePublisher::publish() {
    publisher->start(issue, writers, {});
    emit progress("publishing");
}

void IssuePublisher::cancel() {
    if (!ticket.isEmpty()) bridge->send({{"action", "cancelIssue"}, {"ticket", ticket}});
    timeout.stop();
    publisher->reset();
    sending.reset();
    issue = {};
    writers.clear();
    ticket.clear();
    draftKey.clear();
    tags = {};
    text.clear();
    subject.clear();
    content.clear();
}

void IssuePublisher::fail(const QString &message) {
    cancel();
    emit failed(message);
}
