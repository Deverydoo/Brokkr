#pragma once

#include <QJsonObject>
#include <QString>

#include <cstdio>

// stdout, one JSON object per line. Thread-safe: the reader thread, the
// engine's callbacks and the main loop all write.
namespace protocol {

/// Where events go: the worker's real stdout, set once at start (main.cpp).
void setOutput(std::FILE* out);
void send(const QJsonObject& event);
void error(const QString& id, const QString& message);
void log(const char* level, const QString& text);

}  // namespace protocol
