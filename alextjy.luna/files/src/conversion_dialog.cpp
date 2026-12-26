#include "conversion_dialog.h"
#include "k1.h"
#include "image_host.h"
#include "language.h"
#include "preview.h"
#include "skin.h"
#include "terminal.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QtConcurrentRun>

namespace {
using Conversion::Kind;
using Conversion::Mode;
using Conversion::Options;
using Conversion::Output;

QString category(Kind type) {
    switch (type) {
    case Kind::Image: return QObject::tr("Images");
    case Kind::Video: return QObject::tr("Video");
    case Kind::Audio: return QObject::tr("Audio");
    case Kind::Pdf: return "PDF";
    case Kind::Document: return QObject::tr("Documents");
    case Kind::Spreadsheet: return QObject::tr("Spreadsheets");
    case Kind::Presentation: return QObject::tr("Presentations");
    case Kind::Other: return QObject::tr("Other files");
    }
    Q_UNREACHABLE();
}

class FormatControls final : public QWidget {
public:
    FormatControls(Kind type, Mode tool, const QString &source) : type(type) {
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(0, 0, 0, 0);
        const bool convert = tool != Mode::Compress;
        label->setText(convert ? tr("Output format") : tr("Format"));
        label->setBuddy(format);
        row->addWidget(label);
        row->addWidget(format);
        format->setAccessibleName(label->text());
        for (const auto &name : Conversion::formats(type, tool))
            format->addItem(name.toUpper(), name);
        if (convert && format->count() > 1 && format->currentData() == source)
            format->setCurrentIndex(1);
        if (tool == Mode::Upload) {
            compressionFormat = new QComboBox;
            compressionFormat->setAccessibleName(tr("Format"));
            if (type == Kind::Image || type == Kind::Video || type == Kind::Audio || type == Kind::Pdf) {
                originalFormats = Conversion::formats(type, Mode::Compress);
                compressionFormat->addItem(tr("Original format"), QString());
            }
            for (const auto &name : Conversion::formats(Kind::Other, Mode::Compress))
                compressionFormat->addItem(name.toUpper(), name);
            row->addWidget(compressionFormat);
            connect(compressionFormat, &QComboBox::currentIndexChanged, this, &FormatControls::updateOptions);
        }
        preset->addItems({tr("Smaller"), tr("Balanced quality"), tr("Higher quality")});
        preset->setAccessibleName(tr("Quality"));
        row->addWidget(preset);
        quality->setRange(1, 100);
        quality->setSuffix("%");
        quality->setAccessibleName(tr("Quality"));
        quality->setToolTip(tr("Quality"));
        row->addWidget(quality);
        limit->setRange(0, 32768);
        limit->setSpecialValueText(tr("Original dimensions"));
        limit->setSuffix(tr(" px"));
        limit->setSingleStep(256);
        limit->setAccessibleName(tr("Longest side"));
        limit->setToolTip(tr("Longest side"));
        sizeLabel->setBuddy(limit);
        row->addWidget(sizeLabel);
        row->addWidget(limit);
        row->addStretch();
        connect(format, &QComboBox::currentIndexChanged, this, &FormatControls::updateOptions);
        setMode(convert ? Mode::Convert : Mode::Compress);
        updateOptions();
    }

    void configureUpload(bool compress, bool convert, const QString &source) {
        setMode(compress ? Mode::Compress : Mode::Convert);
        original = source;
        label->setText(convert ? tr("Output format") : tr("Format"));
        target = convert ? format : compressionFormat;
        label->setBuddy(target);
        format->setVisible(convert);
        compressionFormat->setVisible(!convert);
        updateOptions();
    }

    Options options(const QString &source) const {
        auto name = target->currentData().toString();
        if (target == compressionFormat && name.isEmpty() && originalFormats.contains(source))
            name = source;
        return {name, quality->value(), limit->value(), preset->currentIndex(), mode};
    }

    QString note() const {
        const auto name = options(original).format;
        if (name == "zip" || name == "7z")
            return tr("Create a separate archive for each file.");
        if (type == Kind::Image)
            return name == "jpg" ? tr("Animated pictures use the first frame. JPEG uses a white background.")
                                 : tr("Animated pictures use the first frame.");
        if (type == Kind::Pdf && (name == "jpg" || name == "png"))
            return tr("Save all pages as numbered pictures in a new folder.");
        if (type == Kind::Pdf && (name == "txt" || name == "docx"))
            return compressionFormat ? tr("Text export uses the PDF text layer.")
                                     : tr("Text export uses the PDF text layer. Choose PNG or JPG for scans.");
        if (type == Kind::Video)
            return name == "mp3" || name == "wav" || name == "m4a"
                ? tr("Extract the first audio track.") : tr("Keep the first video and audio tracks.");
        if (name == "csv")
            return tr("CSV exports the active sheet only.");
        return {};
    }

    QComboBox *format = new QComboBox;
    QComboBox *compressionFormat = nullptr;

private:
    void setMode(Mode next) {
        if (mode == next)
            return;
        if (mode == Mode::Compress)
            compression = options(original);
        else if (mode == Mode::Convert)
            conversion = options(original);
        mode = next;
        const auto &values = mode == Mode::Compress ? compression : conversion;
        quality->setValue(values.quality);
        preset->setCurrentIndex(values.preset);
    }

    void updateOptions() {
        const auto name = options(original).format;
        const bool archiving = name == "zip" || name == "7z";
        preset->setAccessibleName(archiving ? tr("Compression level") : tr("Quality"));
        preset->setItemText(0, archiving ? tr("Fast") : tr("Smaller"));
        preset->setItemText(1, archiving ? tr("Normal") : tr("Balanced quality"));
        preset->setItemText(2, archiving ? tr("Maximum") : tr("Higher quality"));
        const bool image = type == Kind::Image && !archiving;
        quality->setVisible(image && name != "png" && name != "bmp" && name != "gif");
        const bool resize = image || (type == Kind::Video && (name.isEmpty() || name == "mp4" || name == "webm" ||
                                                             name == "mkv" || name == "mov"));
        limit->setVisible(resize);
        sizeLabel->setVisible(resize);
        preset->setVisible(archiving || (!image && (type == Kind::Video || type == Kind::Audio ||
                            type == Kind::Pdf || name == "pdf") && name != "txt" && name != "docx"
                            && name != "flac" && name != "wav"));
    }

    Kind type;
    QComboBox *target = format;
    Mode mode = Mode::Upload;
    Options compression;
    Options conversion{{}, 95, 0, 2, Mode::Convert};
    QString original;
    QStringList originalFormats;
    QLabel *label = new QLabel;
    QComboBox *preset = new QComboBox;
    QSpinBox *quality = new QSpinBox;
    QSpinBox *limit = new QSpinBox;
    QLabel *sizeLabel = new QLabel(tr("Longest side"));
};

class BatchItem final : public QTreeWidgetItem {
public:
    explicit BatchItem(const QFileInfo &file)
        : QTreeWidgetItem({file.fileName(), prettySize(file.size()), QObject::tr("Ready")}),
          path(file.filePath()), kind(Conversion::kind(path)), source(file.suffix().toLower()) {
        if (source == "jpeg")
            source = "jpg";
        else if (source == "tif")
            source = "tiff";
        setIcon(0, fileIcon(fileEntry(file)));
        setToolTip(0, path);
    }

    const QString path;
    const Kind kind;
    QString source;
    Options options;
    bool skip = false;
    QString link;
    bool pending() const { return !skip && link.isEmpty(); }

    void prepare(Options next, bool uploading) {
        const bool unsupported = next.mode != Mode::Upload && next.format.isEmpty();
        const bool same = !next.format.isEmpty() && next.format == source;
        const bool matching = same && next.mode == Mode::Convert;
        if (matching && uploading)
            next.mode = Mode::Upload;
        const bool skipped = unsupported || (matching && !uploading);
        const bool changed = options.format != next.format || options.mode != next.mode || skip != skipped;
        skip = skipped;
        options = next;
        if (!changed)
            return;
        setToolTip(2, {});
        if (unsupported)
            setText(2, QObject::tr("Unsupported format."));
        else if (skip)
            setText(2, QObject::tr("Already in this format"));
        else if (options.mode == Mode::Upload)
            setText(2, QObject::tr("Upload original"));
        else if (same)
            setText(2, QObject::tr("Reduce File Size") + " · " + options.format.toUpper());
        else
            setText(2, source.toUpper() + " → " + options.format.toUpper());
    }
};

void configureEngine(QWidget *parent) {
    if (!requireComponent(parent, Component::ImageHost))
        return;
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Configure destination"));
    resizeForScreen(&dialog, {640, 380});
    auto *layout = new QVBoxLayout(&dialog);
    auto *terminal = new UpdateTerminal;
    layout->addWidget(terminal);
    auto *close = new QPushButton(QObject::tr("Cancel"));
    layout->addWidget(close, 0, Qt::AlignRight);
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(terminal, &UpdateTerminal::completed, &dialog, [close](int) {
        close->setText(QObject::tr("&Close"));
        close->setFocus();
    });
    QTimer::singleShot(0, terminal, [terminal] {
        terminal->run(componentExecutable(Component::ImageHost), {"init"});
        terminal->setFocus();
    });
    dialog.exec();
}

class BatchDialog final : public QDialog {
public:
    BatchDialog(QWidget *parent, const QStringList &paths, Mode mode, const QString &folder);
    ~BatchDialog() override {
        *stop = true;
        delete host;
    }

private:
    void addPaths(const QStringList &paths);
    void refresh();
    void updateTargets();
    void updateNote();
    void showResult(QTreeWidgetItem *item);
    void configureHost();
    void start();
    void next();
    void converted();
    void completed(const QString &result, const QString &error, bool fatal = false);
    void finish();
    void reject() override;
    BatchItem *file(int index) const { return static_cast<BatchItem *>(files->topLevelItem(index)); }
    bool uploading() const { return mode == Mode::Upload; }
    bool processing() const { return !uploading() || compress->isChecked() || convert->isChecked(); }

    const Mode mode;
    QString folder;
    HostSettings settings;
    ImageHost *host = nullptr;
    std::shared_ptr<std::atomic_bool> stop = std::make_shared<std::atomic_bool>(false);
    QFutureWatcher<Output> worker;
    QTimer advance;
    std::shared_ptr<QTemporaryDir> temporary;
    QMap<Kind, FormatControls *> formats;
    QTreeWidget *files = new QTreeWidget;
    QPushButton *add = new QPushButton(tr("Add Files"));
    QPushButton *remove = new QPushButton(tr("Remove"));
    QPushButton *configure = new QPushButton(tr("Destination…"));
    QCheckBox *compress = new QCheckBox(tr("Reduce File Size"));
    QCheckBox *convert = new QCheckBox(tr("Format Converter"));
    QComboBox *type = new QComboBox;
    QHBoxLayout *controls = new QHBoxLayout;
    QLabel *note = new QLabel;
    QLineEdit *detail = new QLineEdit;
    QLabel *status = new QLabel;
    QProgressBar *progress = new QProgressBar;
    QPushButton *startButton = new QPushButton;
    QPushButton *closeButton = new QPushButton(tr("&Close"));
    QStringList uploadedLinks() const;
    int index = 0;
    int planned = 0;
    int saved = 0;
    int firstError = -1;
    qint64 before = 0;
    qint64 after = 0;
    bool running = false;
    bool encoding = false;
};

BatchDialog::BatchDialog(QWidget *parent, const QStringList &paths, Mode mode, const QString &folder)
    : QDialog(parent), mode(mode), folder(folder) {
    switch (mode) {
    case Mode::Compress:
        setObjectName("compressor");
        setWindowTitle(tr("Reduce File Size"));
        setWindowIcon(art("pictures"));
        startButton->setText(tr("Compress"));
        break;
    case Mode::Convert:
        setObjectName("formatConverter");
        setWindowTitle(tr("Format Converter"));
        setWindowIcon(art("templates"));
        startButton->setText(tr("Convert"));
        break;
    case Mode::Upload:
        setObjectName("imageUpload");
        setWindowTitle(tr("Image Hosting"));
        setWindowIcon(art("network-places"));
        break;
    }
    resizeForScreen(this, {670, 436});
    auto *layout = K1::toolLayout(this);
    auto *banner = new QFrame;
    auto *top = K1::header(banner);
    top->addWidget(add);
    top->addWidget(remove);
    top->addStretch();
    top->addWidget(configure);
    configure->setVisible(uploading());
    layout->addWidget(banner);
    K1::rows(files, K1::row);
    files->setAccessibleName(tr("File name"));
    files->setRootIsDecorated(false);
    files->setUniformRowHeights(true);
    files->setSelectionMode(QAbstractItemView::ExtendedSelection);
    files->setHeaderLabels({tr("File name"), tr("File size"), tr("Status")});
    files->setColumnWidth(0, 202);
    files->setColumnWidth(1, 84);
    files->setTextElideMode(Qt::ElideMiddle);
    layout->addWidget(files, 1);
    detail->setReadOnly(true);
    detail->setAccessibleName(tr("Status"));
    detail->hide();
    layout->addWidget(detail);
    auto *steps = new QHBoxLayout;
    steps->setContentsMargins(K1::pad, K1::tight, K1::pad, 0);
    controls->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::tight);
    auto *beforeUpload = new QLabel(tr("Before upload"));
    beforeUpload->setVisible(uploading());
    steps->addWidget(beforeUpload);
    compress->setObjectName("compressBeforeUpload");
    convert->setObjectName("convertBeforeUpload");
    for (auto *step : {compress, convert}) {
        step->setVisible(uploading());
        steps->addWidget(step);
        connect(step, &QCheckBox::toggled, this, &BatchDialog::refresh);
    }
    steps->addStretch();
    layout->addLayout(steps);
    type->setAccessibleName(tr("File type"));
    controls->addWidget(type);
    layout->addLayout(controls);
    for (auto *label : {note, status}) {
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }
    note->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::gap);
    note->setProperty("k1", "caption");
    layout->addWidget(note);
    layout->addWidget(progress);
    progress->hide();
    auto *actions = K1::footer(layout);
    actions->addWidget(status, 1);
    actions->addWidget(startButton);
    actions->addWidget(closeButton);
    for (auto *button : {add, remove, configure, startButton, closeButton})
        button->setAutoDefault(false);
    connect(add, &QPushButton::clicked, this, [this] {
        addPaths(QFileDialog::getOpenFileNames(this, tr("Add Files"), this->folder));
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        qDeleteAll(files->selectedItems());
        refresh();
    });
    connect(files, &QTreeWidget::itemSelectionChanged, this, [this] {
        remove->setEnabled(!running && !files->selectedItems().isEmpty());
    });
    connect(files, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        showResult(item);
        if (item && !running) {
            const auto index = type->findData(int(static_cast<BatchItem *>(item)->kind));
            if (index >= 0)
                type->setCurrentIndex(index);
        }
    });
    connect(type, &QComboBox::currentIndexChanged, this, &BatchDialog::updateNote);
    connect(configure, &QPushButton::clicked, this, &BatchDialog::configureHost);
    connect(startButton, &QPushButton::clicked, this, &BatchDialog::start);
    connect(closeButton, &QPushButton::clicked, this, &BatchDialog::reject);
    connect(&worker, &QFutureWatcherBase::finished, this, &BatchDialog::converted);
    advance.setSingleShot(true);
    connect(&advance, &QTimer::timeout, this, &BatchDialog::next);

    if (uploading()) {
        QSettings store(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
        store.beginGroup("imageHost");
        settings.standalone = store.value("standalone", !componentExecutable(Component::ImageHost).isEmpty()).toBool();
        settings.port = qBound(1, store.value("port", 36677).toInt(), 65535);
        settings.provider = store.value("provider").toString();
        settings.profile = store.value("profile").toString();
    }
    addPaths(paths);
    if (mode == Mode::Convert && type->count())
        formats.value(Kind(type->currentData().toInt()))->format->setFocus();
    else
        (startButton->isEnabled() ? startButton : add)->setFocus();
}

void BatchDialog::configureHost() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Configure destination"));
    auto *form = new QFormLayout(&dialog);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *mode = new QComboBox;
    mode->addItems({tr("Local upload service"), tr("On-demand engine")});
    mode->setCurrentIndex(settings.standalone);
    form->addRow(tr("Connection"), mode);
    auto *port = new QSpinBox;
    port->setRange(1, 65535);
    port->setValue(settings.port);
    form->addRow(tr("Local port"), port);
    auto *key = new QLineEdit(settings.key);
    key->setMinimumWidth(228);
    key->setEchoMode(QLineEdit::Password);
    key->setPlaceholderText(tr("Optional, for this window only"));
    form->addRow(tr("Access key"), key);
    auto *setup = new QPushButton(tr("Configure destination"));
    setup->setAutoDefault(false);
    form->addRow(setup);
    auto *provider = new QLineEdit(settings.provider);
    auto *profile = new QLineEdit(settings.profile);
    provider->setPlaceholderText(tr("Default provider"));
    provider->setMinimumWidth(228);
    profile->setPlaceholderText(tr("Default profile"));
    form->addRow(tr("Provider ID"), provider);
    form->addRow(tr("Profile name"), profile);
    const auto toggle = [=, &dialog] {
        const bool local = mode->currentIndex() == 0;
        form->setRowVisible(port, local);
        form->setRowVisible(key, local);
        form->setRowVisible(setup, !local);
        dialog.adjustSize();
    };
    connect(mode, &QComboBox::currentIndexChanged, &dialog, toggle);
    connect(setup, &QPushButton::clicked, &dialog, [&dialog] { configureEngine(&dialog); });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    toggle();
    if (!dialog.exec())
        return;
    settings = {mode->currentIndex() == 1, port->value(), key->text(), provider->text().trimmed(),
                profile->text().trimmed()};
    QSettings store(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
    store.beginGroup("imageHost");
    store.setValue("standalone", settings.standalone);
    store.setValue("port", settings.port);
    store.setValue("provider", settings.provider);
    store.setValue("profile", settings.profile);
    updateNote();
}

void BatchDialog::showResult(QTreeWidgetItem *item) {
    const auto text = item ? item->toolTip(2) : QString();
    detail->setVisible(!running && !text.isEmpty());
    detail->setText(text.simplified());
    detail->setToolTip(text);
    detail->setCursorPosition(0);
}

void BatchDialog::addPaths(const QStringList &paths) {
    QSet<QString> known;
    for (int i = 0; i < files->topLevelItemCount(); ++i)
        known.insert(file(i)->path);
    for (const auto &path : paths) {
        const QFileInfo file(path);
        if (known.contains(path) || !file.isFile())
            continue;
        known.insert(path);
        files->addTopLevelItem(new BatchItem(file));
    }
    refresh();
}

void BatchDialog::refresh() {
    const auto count = files->topLevelItemCount();
    startButton->setEnabled(false);
    remove->setEnabled(!running && !files->selectedItems().isEmpty());
    for (auto *step : {compress, convert})
        step->setEnabled(!running && count);
    add->setEnabled(!running);
    type->setEnabled(!running);
    configure->setEnabled(!running);
    closeButton->setText(running ? tr("Cancel") : tr("&Close"));
    showResult(files->currentItem());
    if (running)
        return;
    progress->hide();
    const auto previous = type->currentData();
    QSignalBlocker block(type);
    type->clear();
    QMap<Kind, QString> sources;
    for (int i = 0; processing() && i < count; ++i) {
        const auto kind = file(i)->kind;
        if (kind == Kind::Other && (mode == Mode::Convert || convert->isChecked()))
            continue;
        if (sources.contains(kind)) {
            if (sources.value(kind) != file(i)->source)
                sources[kind].clear();
            continue;
        }
        sources.insert(kind, file(i)->source);
        type->addItem(category(kind), int(kind));
        if (!formats.contains(kind)) {
            auto *options = new FormatControls(kind, mode, file(i)->source);
            formats.insert(kind, options);
            controls->addWidget(options);
            for (auto *selector : {options->format, options->compressionFormat})
                if (selector)
                    connect(selector, &QComboBox::currentIndexChanged, this, &BatchDialog::updateTargets);
        }
    }
    if (uploading())
        for (const auto &[kind, source] : sources.asKeyValueRange())
            formats.value(kind)->configureUpload(compress->isChecked(), convert->isChecked(), source);
    type->setCurrentIndex(qMax(0, type->findData(previous)));
    updateTargets();
}

void BatchDialog::updateTargets() {
    planned = 0;
    int done = 0;
    const int count = files->topLevelItemCount();
    const bool process = processing();
    for (int i = 0; i < count; ++i) {
        auto *item = file(i);
        if (!item->link.isEmpty()) {
            ++done;
            continue;
        }
        Options options;
        if (!process)
            options.mode = Mode::Upload;
        else if (type->findData(int(item->kind)) >= 0)
            options = formats.value(item->kind)->options(item->source);
        item->prepare(options, uploading());
        if (item->pending())
            ++planned;
    }
    const auto skipped = count - planned - done;
    if (uploading())
        startButton->setText(done && planned ? tr("Upload remaining") : tr("Upload"));
    QString summary = count ? fileCount(count) : tr("Add files to begin.");
    if (skipped)
        summary = (uploading() ? tr("Ready to upload %1. Skipping %2.") : tr("Ready to convert %1. Skipping %2."))
                      .arg(planned).arg(skipped);
    status->setText(summary);
    startButton->setEnabled(planned > 0 && !running);
    showResult(files->currentItem());
    updateNote();
}

void BatchDialog::updateNote() {
    const bool show = type->count() > 0;
    type->setVisible(show && type->count() > 1);
    QString message;
    for (auto it = formats.begin(); it != formats.end(); ++it) {
        const bool current = show && int(it.key()) == type->currentData().toInt();
        it.value()->setVisible(current);
        it.value()->setEnabled(!running);
        if (current)
            message = it.value()->note();
    }
    if (uploading()) {
        QString label = settings.standalone ? tr("On-demand engine") : tr("Local upload service");
        if (!settings.provider.isEmpty())
            label += " / " + settings.provider;
        if (!settings.profile.isEmpty())
            label += " / " + settings.profile;
        message = tr("%1. Successful links are copied automatically.").arg(label) + " " + message;
    } else if (show) {
        message = tr("Save a copy next to each original.") + " " + message;
    }
    note->setText(message.trimmed());
}

void BatchDialog::start() {
    if (running || !startButton->isEnabled())
        return;
    if (uploading() && settings.standalone && !requireComponent(this, Component::ImageHost))
        return;
    if (uploading() && settings.standalone && !QFileInfo::exists(QDir::home().filePath(".piclist/data.json"))
        && !QFileInfo::exists(QDir::home().filePath(".piclist/config.json"))) {
        configureEngine(this);
        return;
    }
    // Snapshot the controls once for preflight and the worker, including edits to quality and size.
    updateTargets();
    QSet<Component> checked;
    for (int i = 0; i < files->topLevelItemCount(); ++i) {
        const auto *item = file(i);
        if (!item->pending() || item->options.mode == Mode::Upload)
            continue;
        for (const auto engine : Conversion::dependencies(item->path, item->options)) {
            if (!checked.contains(engine) && !requireComponent(this, engine))
                return;
            checked.insert(engine);
        }
    }
    index = saved = 0;
    firstError = -1;
    before = after = 0;
    running = true;
    *stop = false;
    if (uploading()) {
        host = new ImageHost(this, settings);
        connect(host, &ImageHost::completed, this, &BatchDialog::completed);
    }
    for (int i = 0; i < files->topLevelItemCount(); ++i) {
        auto *item = file(i);
        if (!item->pending())
            continue;
        item->setText(2, tr("Waiting"));
        item->setToolTip(2, {});
    }
    refresh();
    updateNote();
    progress->setRange(0, files->topLevelItemCount());
    progress->setValue(0);
    progress->show();
    next();
}

void BatchDialog::next() {
    while (index < files->topLevelItemCount() && !file(index)->pending())
        progress->setValue(++index);
    if (*stop || index == files->topLevelItemCount())
        return finish();
    auto *item = file(index);
    const auto input = item->path;
    files->scrollToItem(item);
    status->setText(tr("Processing %1 of %2").arg(index + 1).arg(files->topLevelItemCount()));
    const auto options = item->options;
    if (options.mode == Mode::Upload) {
        item->setText(2, tr("Uploading…"));
        host->upload(input);
        return;
    }
    if (uploading()) {
        temporary = std::make_shared<QTemporaryDir>();
        if (!temporary->isValid())
            return completed({}, temporary->errorString(), true);
    }
    item->setText(2, options.mode == Mode::Convert ? tr("Converting…") : tr("Compressing…"));
    encoding = true;
    worker.setFuture(QtConcurrent::run([input, options, stop = stop, stage = temporary] {
        return Conversion::convert(input, options, *stop, stage ? stage->path() : QString());
    }));
}

void BatchDialog::converted() {
    encoding = false;
    const auto result = worker.result();
    if (!result.error.isEmpty() || !uploading()) {
        if (mode == Mode::Compress && !result.path.isEmpty()) {
            before += QFileInfo(file(index)->path).size();
            after += result.bytes;
        }
        return completed(result.path, result.error);
    }
    if (*stop)
        return finish();
    files->topLevelItem(index)->setText(2, tr("Uploading…"));
    host->upload(result.path);
}

void BatchDialog::completed(const QString &result, const QString &error, bool fatal) {
    temporary.reset();
    auto *item = file(index);
    const bool ok = error.isEmpty();
    if (ok) {
        ++saved;
        if (uploading())
            item->link = result;
    } else if (firstError < 0) {
        firstError = index;
    }
    const auto detail = ok ? result : error;
    item->setText(2, ok && !uploading() ? QFileInfo(result).fileName() : detail);
    item->setToolTip(2, detail);
    progress->setValue(++index);
    if (fatal || *stop || index == files->topLevelItemCount())
        return finish();
    advance.start(0);
}

QStringList BatchDialog::uploadedLinks() const {
    QStringList links;
    for (int i = 0; i < files->topLevelItemCount(); ++i) {
        const auto &link = file(i)->link;
        if (!link.isEmpty())
            links.append(link);
    }
    return links;
}

void BatchDialog::finish() {
    running = false;
    advance.stop();
    if (host) {
        host->disconnect(this);
        host->cancel();
        host->deleteLater();
        host = nullptr;
    }
    temporary.reset();
    for (int i = index; i < files->topLevelItemCount(); ++i) {
        auto *item = file(i);
        if (item->pending())
            item->setText(2, *stop ? tr("Cancelled") : tr("Skipped"));
    }
    refresh();
    const auto total = files->topLevelItemCount();
    if (total) {
        int selected = qMax(firstError, 0);
        while (saved && selected < total - 1 && file(selected)->toolTip(2).isEmpty())
            ++selected;
        auto *item = file(selected);
        files->setCurrentItem(item);
        showResult(item);
    }
    QString summary;
    if (uploading()) {
        const auto links = uploadedLinks();
        if (saved)
            QApplication::clipboard()->setText(links.join('\n'));
        summary = !saved ? tr("No links copied.") : tr("Copied %1 of %2 links.").arg(links.size()).arg(total);
    } else if (mode == Mode::Convert) {
        summary = tr("Converted %1 of %2.").arg(saved).arg(planned);
        if (planned < total)
            summary += " " + tr("Skipped %1.").arg(total - planned);
    } else {
        summary = tr("Saved %1 of %2. %3 → %4").arg(saved).arg(total).arg(prettySize(before), prettySize(after));
    }
    status->setText(*stop ? tr("Cancelled. %1").arg(summary) : summary);
}

void BatchDialog::reject() {
    if (!running) {
        QDialog::reject();
        return;
    }
    *stop = true;
    status->setText(tr("Cancelling…"));
    if (encoding)
        return;
    finish();
}
}

void showConversionDialog(QWidget *parent, const QStringList &paths, Mode mode, const QString &folder) {
    auto *dialog = new BatchDialog(parent, paths, mode, folder);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}

void Preview::compress(QWidget *parent, const QStringList &paths) {
    if (!paths.isEmpty())
        showConversionDialog(parent, paths, Mode::Compress, QFileInfo(paths.first()).absolutePath());
}
