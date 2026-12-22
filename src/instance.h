#pragma once

#include <QLocalServer>
#include <QObject>
#include <functional>

// Keeps wavelay to one overlay, and lets a second `wavelay` steer the first:
// one line in, "ok" or the reason why not back.
class Instance : public QObject {
    Q_OBJECT

public:
    explicit Instance(const QString &socket = defaultSocket(), QObject *parent = nullptr);

    static QString defaultSocket();
    enum Answer { NotRunning, Done, Refused };
    static Answer send(const QString &line, QString *problem, const QString &socket = defaultSocket());

    bool listen(const std::function<bool(const QString &line, QString *problem)> &handler);

private:
    QString m_socket;
    QLocalServer m_server;
    std::function<bool(const QString &, QString *)> m_handler;
};
