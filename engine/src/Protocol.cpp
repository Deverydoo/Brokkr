#include "Protocol.h"

#include <QJsonDocument>

#include <cstdio>
#include <mutex>

namespace protocol {

namespace {
std::mutex& outMutex()
{
    static std::mutex m;
    return m;
}
}  // namespace

void send(const QJsonObject& event)
{
    const QByteArray line = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
    std::lock_guard<std::mutex> lock(outMutex());
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fflush(stdout);
}

void error(const QString& id, const QString& message)
{
    send({{"type", "error"}, {"id", id}, {"message", message}});
}

void log(const char* level, const QString& text)
{
    send({{"type", "log"}, {"level", QString::fromLatin1(level)}, {"text", text}});
}

}  // namespace protocol
