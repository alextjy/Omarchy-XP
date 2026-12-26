#include "fileprogress.h"
#include "skin.h"

#include <QDir>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>

using Files::Action;
using Files::ArchivePhase;

namespace {
QString title(Action action) {
    switch (action) {
    case Action::Copy: return QObject::tr("Copying…");
    case Action::Move: return QObject::tr("Moving…");
    case Action::Trash: return QObject::tr("Moving to the Recycle Bin…");
    case Action::Erase: return QObject::tr("Deleting…");
    case Action::Restore: return QObject::tr("Restoring…");
    case Action::Compress: return QObject::tr("Compressing…");
    case Action::UpdateArchive: return QObject::tr("Updating archive…");
    case Action::TestArchive: return QObject::tr("Testing archive…");
    case Action::Extract:
    case Action::ExtractHere: return QObject::tr("Extracting…");
    default: return QObject::tr("Working…");
    }
}

void transferIcons(K1::Transfer *clip, Action action, bool batch, bool emptyBin) {
    const auto source = emptyBin ? "full" : action == Action::Restore ? "trash"
                        : action == Action::Extract || action == Action::ExtractHere ? "archive" : "folder";
    const auto target = action == Action::Trash ? "full" : emptyBin ? "trash"
                        : action == Action::Erase ? "remove"
                        : action == Action::Compress || action == Action::UpdateArchive ? "archive"
                        : action == Action::TestArchive ? "info" : "opened";
    clip->setIcons(art(source), art(batch ? "copy" : "text"), art(target));
}

void showPath(QLabel *label, const QString &path) {
    auto line = path;
    line.replace('\n', ' ').replace('\r', ' ');
    label->setText(label->fontMetrics().elidedText(line, Qt::ElideMiddle, label->width()));
    label->setToolTip(Qt::convertFromPlainText(path));
    label->setAccessibleName(path);
}
}

FileProgress::FileProgress(QWidget *parent, const QList<Files::Change> &items, bool emptyBin)
    : QDialog(parent), changes(items), emptyBin(emptyBin),
      animate(!QFile::exists(QDir::homePath() + "/.local/state/omarchy/toggles/hypr/no-animations.lua")) {
    setObjectName("fileProgress");
    setWindowModality(parent && !emptyBin ? Qt::WindowModal : Qt::ApplicationModal);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setFixedWidth(336);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(K1::group, K1::inset, K1::group, K1::inset);
    layout->setSpacing(K1::tight);
    clip = new K1::Transfer;
    if (!changes.isEmpty()) {
        transferIcons(clip, changes.first().action, changes.size() > 1, emptyBin);
        clip->setRunning(animate);
    }
    layout->addWidget(clip);
    name = new QLabel;
    location = new QLabel;
    for (auto *line : {name, location}) {
        line->setTextFormat(Qt::PlainText);
        line->setFixedWidth(304);
        layout->addWidget(line);
    }
    if (!changes.isEmpty() && changes.first().isArchive()) {
        activity = std::make_shared<Files::ArchiveActivity>();
        member = new QLabel;
        member->setObjectName("archiveMember");
        member->setFixedWidth(304);
        member->setTextFormat(Qt::PlainText);
        layout->addWidget(member);
    }
    bar = new QProgressBar;
    layout->addSpacing(K1::tight);
    bar->setFixedHeight(20);
    bar->setTextVisible(false);
    layout->addWidget(bar);
    if (activity) {
        speed = new QLabel;
        speed->setObjectName("archiveSpeed");
        speed->setFixedWidth(304);
        speed->setTextFormat(Qt::PlainText);
        layout->addWidget(speed);
    }
    auto *row = new QHBoxLayout;
    row->setSpacing(K1::gap);
    status = new QLabel;
    status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    cancel = new QPushButton(tr("Cancel"));
    row->addWidget(status, 1);
    if (activity) {
        pause = new QPushButton(tr("Pause"));
        pause->setCheckable(true);
        connect(pause, &QPushButton::clicked, this, [this] {
            job.setSuspended(state() == State::Running);
            sample.invalidate();
            updateControls();
        });
        row->addWidget(pause);
    }
    row->addWidget(cancel);
    layout->addSpacing(K1::tight);
    layout->addLayout(row);
    setFixedHeight(sizeHint().height());

    connect(cancel, &QPushButton::clicked, this, &FileProgress::reject);

    auto *timer = new QTimer(this);
    timer->setInterval(100);
    connect(timer, &QTimer::timeout, this, &FileProgress::refresh);
    connect(&job, &QFutureWatcherBase::finished, timer, &QTimer::stop);
    connect(&job, &QFutureWatcherBase::finished, this, &FileProgress::updateControls);
    QTimer::singleShot(450, this, [this, timer] {
        // Synchronous archive dialogs can be paused before this delay expires.
        const auto current = state();
        if (current == State::Running || current == State::Paused) {
            refresh();
            show();
            timer->start();
        }
    });
}

FileProgress::State FileProgress::state() const {
    if (!job.isRunning())
        return State::Inactive;
    if (stopped->load())
        return State::Cancelling;
    return job.isSuspending() || job.isSuspended() ? State::Paused : State::Running;
}

void FileProgress::updateControls() {
    const auto current = state();
    const bool paused = current == State::Paused;
    const bool active = current == State::Running || paused;
    clip->setRunning(animate && current == State::Running);
    cancel->setEnabled(active);
    if (pause) {
        pause->setEnabled(active);
        pause->setVisible(active);
        pause->setChecked(paused);
        pause->setText(paused ? tr("Resume") : tr("Pause"));
        speed->setText(paused ? tr("Paused") : QString());
    }
    if (current == State::Cancelling) {
        status->setToolTip({});
        status->setText(tr("Cancelling…"));
    }
}

void FileProgress::reject() {
    if (!job.isRunning())
        return QDialog::reject();
    // Cancelling the future itself would discard undo records for completed items.
    if (stopped->exchange(true))
        return;
    job.resume();
    updateControls();
}

void FileProgress::refresh() {
    if (state() != State::Running)
        return;
    // A synchronous archive dialog can appear before the worker sets its range.
    const int total = qMax<int>(job.progressMaximum(), changes.size());
    const int value = job.progressValue();
    if (total <= 0 || value >= total)
        return;
    const int step = total / changes.size();
    const int current = value / step;
    const auto &item = changes.at(current);
    const bool changed = index != current;
    if (changed) {
        index = current;
        setWindowTitle(emptyBin ? tr("Empty Recycle Bin") : title(item.action));
        bar->setAccessibleName(windowTitle());
        transferIcons(clip, item.action, changes.size() > 1, emptyBin);
        const auto file = item.from.isEmpty() || item.action == Action::Compress ? item.to : item.from;
        showPath(name, QFileInfo(file).fileName());
        QString folder = QFileInfo(item.to).path();
        if (item.action == Action::ExtractHere)
            folder = item.to;
        if (item.action == Action::Trash)
            folder = locationName(recycleBin);
        if (item.action == Action::Erase || item.action == Action::TestArchive || item.action == Action::UpdateArchive) {
            showPath(location, emptyBin ? locationName(recycleBin) : QFileInfo(file).path());
        } else if (item.action == Action::Copy || item.action == Action::Move) {
            const auto source = QFileInfo(file).path();
            showPath(location, tr("From %1 to %2").arg(locationName(source), locationName(folder)));
            const auto fullPath = tr("From %1 to %2").arg(source, folder);
            location->setAccessibleName(fullPath);
            location->setToolTip(Qt::convertFromPlainText(fullPath));
        } else {
            showPath(location, tr("To %1").arg(folder));
        }
    }

    if (animate)
        ++frame;

    const bool busy = changes.size() == 1 && value == 0;
    bar->setRange(0, busy ? 0 : total);
    bar->setValue(busy ? frame : value);
    if (item.isArchive() && activity) {
        refreshArchive(value, total, changed);
        return;
    }
    QStringList details;
    if (changes.size() > 1)
        details << tr("Item %1 of %2").arg(current + 1).arg(changes.size());
    if (value % step)
        details << job.progressText();
    const auto text = details.join("    ");
    status->setToolTip(text);
    status->setText(status->fontMetrics().elidedText(text, Qt::ElideMiddle, status->width()));
}

void FileProgress::refreshArchive(int value, int total, bool changed) {
    QMutexLocker lock(&activity->mutex);
    if (activity->item != index)
        return;
    const auto stage = activity->phase;
    const auto path = activity->member;
    const auto bytes = activity->done;
    const auto size = activity->total;
    lock.unlock();

    auto caption = title(changes.at(index).action);
    switch (stage) {
    case ArchivePhase::Scanning: caption = tr("Scanning files…"); break;
    case ArchivePhase::Checking: caption = tr("Checking original archive…"); break;
    case ArchivePhase::Verifying: caption = tr("Verifying archive…"); break;
    case ArchivePhase::Saving: caption = tr("Saving files…"); break;
    case ArchivePhase::Processing: break;
    }
    if (changes.size() > 1)
        caption += "  " + tr("Item %1 of %2").arg(index + 1).arg(changes.size());
    if (value)
        caption += "  " + QString::number(qint64(value) * 100 / total) + "%";
    setWindowTitle(caption);
    showPath(member, path);
    if (changed || phase != stage || !sample.isValid() || bytes < startBytes) {
        phase = stage;
        startBytes = bytes;
        sample.start();
        speed->clear();
    }
    const auto amount = size > 0 ? prettySize(bytes) + " / " + prettySize(size) : QString();
    status->setToolTip(amount);
    status->setText(status->fontMetrics().elidedText(amount, Qt::ElideMiddle, status->width()));
    const auto elapsed = sample.elapsed();
    if (elapsed < 500 || bytes <= startBytes || size <= 0)
        return;
    const auto rate = double(bytes - startBytes) * 1000 / elapsed;
    auto line = tr("%1/s").arg(prettySize(qint64(rate)));
    if (bytes < size) {
        const auto left = qMax<qint64>(1, qCeil((size - bytes) / rate));
        const auto time = QString("%1:%2:%3").arg(left / 3600).arg(left / 60 % 60, 2, 10, QChar('0'))
                                               .arg(left % 60, 2, 10, QChar('0'));
        line += "    " + tr("%1 remaining").arg(time);
    }
    speed->setText(speed->fontMetrics().elidedText(line, Qt::ElideRight, speed->width()));
}

void FileProgress::start() {
    job.setFuture(QtConcurrent::run([items = changes, stop = stopped, state = activity](QPromise<Files::Result> &promise) {
        promise.addResult(Files::apply(items, &promise, stop.get(), state.get()));
    }));
}

Files::Result FileProgress::run() {
    QEventLoop loop;
    connect(&job, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
    start();
    // Block the owning manager while its synchronous preview or test runs.
    // Otherwise it could be closed during the normal progress window delay.
    if (parentWidget() && !changes.isEmpty() && changes.first().isArchive()) {
        refresh();
        show();
    }
    loop.exec();
    job.waitForFinished();
    hide();
    return job.result();
}
