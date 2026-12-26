#pragma once

#include "operations.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <memory>

namespace K1 { class Transfer; }
class QLabel;
class QProgressBar;
class QPushButton;

class FileProgress final : public QDialog {
public:
    FileProgress(QWidget *parent, const QList<Files::Change> &changes, bool emptyBin = false);
    void start();
    Files::Result run();
    QFutureWatcher<Files::Result> job;
    void reject() override;

private:
    enum class State { Inactive, Running, Paused, Cancelling };
    State state() const;
    void updateControls();
    void refresh();
    void refreshArchive(int value, int total, bool changed);

    const QList<Files::Change> changes;
    const bool emptyBin;
    const bool animate;
    const std::shared_ptr<std::atomic_bool> stopped = std::make_shared<std::atomic_bool>(false);
    K1::Transfer *clip;
    QLabel *name;
    QLabel *location;
    QLabel *status;
    QProgressBar *bar;
    std::shared_ptr<Files::ArchiveActivity> activity;
    QLabel *member = nullptr;
    QLabel *speed = nullptr;
    Files::ArchivePhase phase = Files::ArchivePhase::Scanning;
    QElapsedTimer sample;
    qint64 startBytes = 0;
    QPushButton *pause = nullptr;
    QPushButton *cancel;
    int index = -1;
    int frame = 0;
};
