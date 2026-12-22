#pragma once

#include <QImage>
#include <functional>
#include <memory>

// Each viewer owns its Wayland output and pointer for exactly the time
// the desktop tab is visible. The taskbar's preview sessions are independent.
struct RemoteDisplay {
    using Receive = std::function<void(const QImage &, int transform)>;
    static std::unique_ptr<RemoteDisplay> open(const QString &output, Receive receive);
    virtual ~RemoteDisplay() = default;
    virtual void next(int delay) = 0;
    virtual bool point(const QString &kind, int x, int y) = 0;
};

void registerRemote(const char *uri);
