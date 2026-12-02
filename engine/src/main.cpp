// BrokkrWorker: the engine, driven by the app over stdin/stdout (PROTOCOL.md).
//
// A reader thread takes commands off stdin. `cancel` is acted on at once
// (a generation may be running); everything else is queued for the main
// thread, which runs one command at a time.

#include "Engine.h"
#include "Protocol.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#pragma comment(lib, "mfplat.lib")
#endif

namespace {

std::mutex queueMutex;
std::condition_variable queueReady;
std::deque<QJsonObject> queue;
bool inputClosed = false;

void onLog(sd_log_level_t level, const char* text, void*)
{
    if (!text)
        return;
    QString t = QString::fromUtf8(text).trimmed();
    if (t.isEmpty())
        return;
    const char* name = level == SD_LOG_ERROR ? "error" : level == SD_LOG_WARN ? "warn"
                     : level == SD_LOG_INFO ? "info" : "debug";
    if (level == SD_LOG_DEBUG || level == SD_LOG_VERBOSE)
        return;     // too much for the app's log; INFO and above only
    protocol::log(name, t);
}

}  // namespace

int main(int argc, char* argv[])
{
#ifdef _WIN32
    // The protocol gets a private copy of stdout, and stdout itself then goes
    // to stderr: stable-diffusion.cpp draws progress bars with printf, and
    // nothing a library prints may land between two events.
    _setmode(_fileno(stdin), _O_BINARY);
    const int protocolFd = _dup(_fileno(stdout));
    if (protocolFd >= 0) {
        _setmode(protocolFd, _O_BINARY);   // no CRLF translation inside JSON lines
        protocol::setOutput(_fdopen(protocolFd, "wb"));
        std::fflush(stdout);
        _dup2(_fileno(stderr), _fileno(stdout));
    }
#endif
    QCoreApplication app(argc, argv);
    sd_set_log_callback(&onLog, nullptr);
#ifdef _WIN32
    // Media Foundation writes the MP4s (Mp4Writer); videos are saved on this thread.
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE);
#endif

    Engine engine;
    protocol::send({{"type", "ready"},
                    {"version", QStringLiteral(BROKKR_VERSION)},
                    {"sd_version", QString::fromUtf8(sd_version())},
                    {"sd_commit", QString::fromUtf8(sd_commit())},
                    {"system", QString::fromUtf8(sd_get_system_info()).trimmed()}});

    std::thread reader([&engine] {
        std::string line;
        while (std::getline(std::cin, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty())
                continue;
            QJsonParseError pe;
            const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(line), &pe);
            if (!doc.isObject()) {
                protocol::error({}, QStringLiteral("Not a JSON command: %1").arg(pe.errorString()));
                continue;
            }
            const QJsonObject cmd = doc.object();
            if (cmd.value("cmd").toString() == QLatin1String("cancel")) {
                engine.cancel();
                continue;
            }
            std::lock_guard<std::mutex> lock(queueMutex);
            queue.push_back(cmd);
            queueReady.notify_one();
        }
        std::lock_guard<std::mutex> lock(queueMutex);
        inputClosed = true;      // the app went away: finish and exit
        queueReady.notify_one();
    });
    reader.detach();

    for (;;) {
        QJsonObject cmd;
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            queueReady.wait(lock, [] { return !queue.empty() || inputClosed; });
            if (queue.empty())
                break;
            cmd = queue.front();
            queue.pop_front();
        }
        const QString name = cmd.value("cmd").toString();
        if (name == QLatin1String("load")) {
            QString error;
            const QJsonObject model = cmd.value("model").toObject();
            if (engine.load(model, &error))
                protocol::send({{"type", "loaded"}, {"key", model.value("key").toString()}});
            else
                protocol::error(cmd.value("id").toString(), error);
        } else if (name == QLatin1String("generate")) {
            engine.generate(cmd);
        } else if (name == QLatin1String("upscale")) {
            engine.upscale(cmd);
        } else if (name == QLatin1String("unload")) {
            engine.unload();
            protocol::send({{"type", "unloaded"}});
        } else if (name == QLatin1String("quit")) {
            break;
        } else {
            protocol::error(cmd.value("id").toString(), QStringLiteral("Unknown command: %1").arg(name));
        }
    }
    engine.unload();
    std::fflush(stdout);
    // The reader thread may be blocked in getline; don't wait for it.
    std::quick_exit(0);
}
