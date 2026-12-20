#pragma once

#include <QFutureWatcher>
#include <optional>
#include <utility>

// Folder scans publish one complete result. A replacement takes ownership of
// the UI immediately, while Stop keeps it busy until the worker finishes.
class ScanJob final : public QObject {
public:
    ~ScanJob() override { cancel(); }

    bool isRunning() const { return active != nullptr; }

    void cancel() {
        if (active)
            active->cancel();
    }

    template<typename Result, typename Progress, typename Finished>
    void start(const QFuture<Result> &future, Progress progress, Finished finished) {
        cancel();
        auto *watch = new QFutureWatcher<Result>(this);
        active = watch;
        connect(watch, &QFutureWatcherBase::progressTextChanged, this, [this, watch, progress](const QString &text) {
            if (watch == active)
                progress(text);
        });
        connect(watch, &QFutureWatcherBase::finished, this, [this, watch, finished] {
            watch->deleteLater();
            if (watch != active)
                return;
            active = nullptr;
            std::optional<Result> result;
            if (!watch->isCanceled())
                result = watch->future().takeResult();
            finished(std::move(result));
        });
        watch->setFuture(future);
    }

private:
    QFutureWatcherBase *active = nullptr;
};
