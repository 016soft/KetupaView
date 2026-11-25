#pragma once

// A minimal HTTP/1.1 server for the updater tests: one request per
// connection, answered from a path -> response table, recording the
// Authorization header each path was requested with.

#include <QEventLoop>
#include <QHash>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <functional>

struct Response {
    int status = 200;
    QByteArray body;
    QByteArray location;
};

// One request per connection, answered from a path -> response table.
class FakeServer final : public QTcpServer {
public:
    explicit FakeServer(const QHostAddress &address)
    {
        listening = listen(address);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { serve(socket); });
            }
        });
    }

    QString base() const
    {
        return QStringLiteral("http://%1:%2").arg(serverAddress().toString()).arg(serverPort());
    }

    bool listening = false;
    QHash<QByteArray, Response> routes;
    // Path -> the Authorization header it was requested with.
    QHash<QByteArray, QByteArray> authorization;

private:
    void serve(QTcpSocket *socket)
    {
        QByteArray &buffer = buffers_[socket];
        buffer += socket->readAll();
        if (!buffer.contains("\r\n\r\n")) {
            return;
        }
        const QList<QByteArray> lines = buffer.left(buffer.indexOf("\r\n\r\n")).split('\n');
        const QByteArray path = lines.front().split(' ').value(1);
        QByteArray auth;
        for (const QByteArray &line : lines) {
            if (line.toLower().startsWith("authorization:")) {
                auth = line.mid(14).trimmed();
            }
        }
        authorization.insert(path, auth);
        const Response response = routes.value(path, Response{404, "missing", {}});
        QByteArray reply = "HTTP/1.1 " + QByteArray::number(response.status) + " X\r\n" +
                           "Content-Length: " + QByteArray::number(response.body.size()) +
                           "\r\nConnection: close\r\n";
        if (!response.location.isEmpty()) {
            reply += "Location: " + response.location + "\r\n";
        }
        socket->write(reply + "\r\n" + response.body);
        socket->disconnectFromHost();
        buffers_.remove(socket);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }

    QHash<QTcpSocket *, QByteArray> buffers_;
};

// Runs the event loop until done() is called or 15 seconds pass.
inline bool waitFor(const std::function<void(std::function<void()>)> &start)
{
    QEventLoop loop;
    bool finished = false;
    QTimer::singleShot(15000, &loop, &QEventLoop::quit);
    start([&] {
        finished = true;
        loop.quit();
    });
    if (!finished) {
        loop.exec();
    }
    return finished;
}

