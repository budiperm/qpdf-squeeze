// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "SingleInstanceIpc.hh"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>

namespace qpdf_squeeze
{

SingleInstanceIpc::SingleInstanceIpc(QObject* parent) : QObject(parent)
{
}

SingleInstanceIpc::~SingleInstanceIpc()
{
    if (server_ != nullptr) {
        server_->close();
    }
}

QString
SingleInstanceIpc::serverName(bool quick_mode)
{
    QByteArray const hash =
        QCryptographicHash::hash(QDir::homePath().toUtf8(), QCryptographicHash::Sha256)
            .toHex()
            .left(12);
    return (quick_mode ? QStringLiteral("qpdf-squeeze-quick-ipc-")
                       : QStringLiteral("qpdf-squeeze-ipc-")) +
        QString::fromLatin1(hash);
}

bool
SingleInstanceIpc::tryForwardToExisting(LaunchRequest const& request, bool quick_mode)
{
    QLocalSocket socket;
    socket.connectToServer(serverName(quick_mode), QIODevice::WriteOnly);
    if (!socket.waitForConnected(250)) {
        return false;
    }

    QByteArray const payload = request.toJsonLine();
    qint64 const written = socket.write(payload);
    if (written != payload.size()) {
        return false;
    }
    socket.flush();
    socket.waitForBytesWritten(500);
    socket.disconnectFromServer();
    return true;
}

bool
SingleInstanceIpc::startListening(bool quick_mode)
{
    QString const name = serverName(quick_mode);
    QLocalServer::removeServer(name);

    server_ = new QLocalServer(this);
    server_->setSocketOptions(QLocalServer::UserAccessOption);
    connect(server_, &QLocalServer::newConnection, this, &SingleInstanceIpc::onNewConnection);
    return server_->listen(name);
}

void
SingleInstanceIpc::stopListening()
{
    if (server_ != nullptr) {
        server_->close();
        server_->deleteLater();
        server_ = nullptr;
    }
}

void
SingleInstanceIpc::onNewConnection()
{
    while (server_ != nullptr && server_->hasPendingConnections()) {
        QLocalSocket* client = server_->nextPendingConnection();
        if (client == nullptr) {
            continue;
        }
        auto* buffer = new QByteArray();
        connect(client, &QLocalSocket::readyRead, this, [this, client, buffer]() {
            buffer->append(client->readAll());
            qsizetype newline_idx = buffer->indexOf('\n');
            while (newline_idx >= 0) {
                QByteArray const line = buffer->left(newline_idx).trimmed();
                buffer->remove(0, newline_idx + 1);
                LaunchRequest req;
                if (!line.isEmpty() && LaunchRequest::fromJson(line, req)) {
                    emit requestReceived(req);
                }
                newline_idx = buffer->indexOf('\n');
            }
        });
        connect(client, &QLocalSocket::disconnected, this, [client, buffer]() {
            delete buffer;
            client->deleteLater();
        });
    }
}

} // namespace qpdf_squeeze
