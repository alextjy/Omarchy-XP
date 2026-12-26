#include "archives.h"
#include "app_properties.h"
#include "localsend.h"
#include "control.h"
#include "catalog.h"
#include "k1.h"
#include "clamav.h"
#include "diskusage.h"
#include "explorer.h"
#include "language.h"
#include "operations.h"
#include "preview.h"
#include "tailscale.h"
#include "treemap.h"
#include "updates.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QTemporaryDir>
#include <QtConcurrentRun>
#include <QUrl>
#include <csignal>

static QString jobPath;

QString controlJob() {
    return jobPath;
}

void controlProgress(const QJsonObject &data) {
    const auto path = controlJob();
    if (path.isEmpty()) return;
    QSaveFile file(path + ".progress");
    if (file.open(QIODevice::WriteOnly)) {
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        file.write(QJsonDocument(data).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

namespace {
std::atomic_bool stopped = false;

QJsonObject failure(const QString &code, const QString &detail = {}) {
    return {{"error", code}, {"detail", detail}};
}

QStringList strings(const QJsonValue &value) {
    QStringList result;
    for (const auto &item : value.toArray())
        result.append(item.toString());
    return result;
}

QJsonObject options(const QJsonObject &args) {
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
    const auto changes = args.value("changes").toObject();
    const auto current = favoritePaths();
    if (args.contains("expected") && current != strings(args.value("expected")))
        return failure("conflict");
    auto path = args.value("path").toString();
    const auto location = args.value("location").toString();
    if (!location.isEmpty() && !path.isEmpty()) return failure("invalid");
    if (location == "computer") path = computer;
    if (location == "trash") path = recycleBin;
    if (location == "search") path = location;
    else if (location.isEmpty() && !path.isEmpty()) path = QDir::cleanPath(path);
    const Location folder{path, location == "search" ? "*" : ""};
    const auto order = toolbarOrder(settings);
    QJsonObject values{{"sidebarWidth", settings.value("sidebarWidth", K1::rail).toInt()},
                       {"toolbar", toolbarVisible(settings)},
                       {"view", savedView(settings, folder)},
                       {"toolOrder", QJsonArray::fromStringList(order)},
                       {"favorites", QJsonArray::fromStringList(current)}};
    for (auto name : {"rememberViews", "tasks", "addressBar", "status", "hidden"})
        values.insert(name, settings.value(name, QString(name) != "hidden").toBool());
    if (settings.status() != QSettings::NoError)
        return failure("corrupt");
    const bool resetViews = args.value("resetViews").toBool();
    if (resetViews && !path.isEmpty()) return failure("invalid");
    if (!resetViews && changes.isEmpty()) return values;
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        const auto field = it.key();
        const auto value = it.value();
        if (!values.contains(field) || value.type() != values.value(field).type())
            return failure("invalid");
        if (value.isArray()) {
            const auto entries = strings(value);
            if (entries.contains("") || QSet<QString>(entries.begin(), entries.end()).size() != entries.size())
                return failure("invalid");
            if (field == "toolOrder" && (entries.size() != order.size() ||
                    !std::all_of(entries.begin(), entries.end(), [&](const QString &id) { return order.contains(id); })))
                return failure("invalid");
            for (const auto &item : entries)
                if (field == "favorites" && (!QDir::isAbsolutePath(item) || (!current.contains(item) && !QFileInfo(item).isDir())))
                    return failure("invalid");
        }
        const int number = value.toInt(-1);
        if ((field == "view" && (number < 0 || number > 5))
                || (field == "sidebarWidth" && (number < 0 || number > 16384)))
            return failure("invalid");
    }
    if (resetViews) settings.remove("folderViews");
    const auto key = folderViewKey(folder, changes.value("rememberViews").toBool(values.value("rememberViews").toBool()));
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        const auto value = it.value();
        settings.setValue(it.key() == "view" ? key : it.key(),
                          value.isArray() ? QVariant(strings(value)) : value.toVariant());
    }
    settings.sync();
    if (settings.status() != QSettings::NoError)
        return failure("save");
    return options({{"path", args.value("path")}, {"location", location}});
}

QJsonObject listFiles(const QString &operation, const QJsonObject &args) {
    Location location{args.value("path").toString(), args.value("pattern").toString(),
                      args.value("contents").toString(), args.value("recursive").toBool(true)};
    if (operation == "trash.list")
        location.path = recycleBin;
    if (operation == "files.drives")
        location.path = computer;
    if (location.folder() && (!QDir::isAbsolutePath(location.path) || !QFileInfo(location.path).isDir()))
        return failure("invalid");
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
    const bool hidden = args.value("hidden").toBool(settings.value("hidden", false).toBool());
    const QStringList columns{"name", "size", "type", "modified", "folder"};
    const int column = columns.indexOf(args.value("sort").toString("name"));
    if (column < 0) return failure("invalid");
    Catalog model(nullptr);
    const auto direction = args.value("descending").toBool() ? Qt::DescendingOrder : Qt::AscendingOrder;
    model.resetLocation(location, args.value("filter").toString(), {column, direction, args.contains("sort")});
    model.replace(scan(location, hidden), location);
    QJsonArray items;
    for (int index = 0; index < model.rowCount(); ++index) {
        const auto &entry = model.at(index);
        items.append(QJsonObject{{"path", entry.path()}, {"name", entry.name}, {"folder", entry.file.isDir()},
                                 {"original", entry.original}, {"size", entry.size}, {"type", entry.type}, {"icon", entry.icon},
                                 {"mounts", QJsonArray::fromStringList(entry.mounts)}, {"group", entry.group},
                                 {"modified", entry.file.lastModified().toMSecsSinceEpoch()},
                                 {"capacity", entry.capacity}, {"free", entry.free}});
    }
    QJsonObject output{{"items", items}};
    if (operation == "trash.list" && args.value("filter").toString().isEmpty()) {
        QJsonArray expected;
        for (int index = 0; index < model.rowCount(); ++index) {
            const auto path = model.at(index).path();
            expected.append(QJsonObject{{"path", path}, {"identity", QString::fromLatin1(Files::identity(path).toHex())}});
        }
        output.insert("expected", expected);
    }
    return output;
}

QJsonObject fileResult(const Files::Result &result) {
    using Files::Action;
    QJsonArray steps;
    for (const auto &item : result.undo) {
        if (item.expected.isEmpty()) continue;
        const auto kind = item.action == Action::Restore ? "restore" : item.action == Action::Move ? "move" : "trash";
        steps.append(QJsonObject{{"kind", kind}, {"path", item.from}, {"destination", item.to},
                                 {"identity", QString::fromLatin1(item.expected.toHex())}});
    }
    QJsonObject output{{"completed", result.completed}, {"created", QJsonArray::fromStringList(result.created)},
                       {"undo", steps}};
    if (!result.error.isEmpty()) {
        output.insert("error", "failed");
        output.insert("detail", result.error);
    }
    return output;
}

QJsonObject paste(const QJsonObject &args) {
    using Files::Action;
    const auto mode = args.value("mode").toString();
    const auto action = mode == "link" ? Action::Link : mode == "cut" ? Action::Move : Action::Copy;
    const QDir directory(args.value("destination").toString());
    if (!directory.isAbsolute() || !directory.exists()) return failure("invalid");
    QStringList reserved;
    QList<Files::Change> changes;
    for (const auto &path : strings(args.value("paths"))) {
        const auto stamp = Files::identity(path);
        if (!QDir::isAbsolutePath(path) || stamp.isEmpty()) return failure("conflict");
        const auto name = QFileInfo(path).fileName();
        const auto target = directory.filePath(action == Action::Link ? QObject::tr("Shortcut to %1").arg(name) : name);
        if (action == Action::Move && target == path) continue;
        const auto destination = Files::availableName(target, reserved);
        changes.append({action, path, destination, stamp});
        reserved.append(destination);
    }
    return fileResult(Files::apply(changes));
}

QJsonObject emptyTrash(const QJsonObject &args) {
    if (!args.value("confirm").toBool()) return failure("permission");
    QSet<QString> current;
    for (const auto &entry : scan({recycleBin}, true))
        current.insert(entry.path());
    QList<Files::Change> changes;
    for (const auto &item : args.value("expected").toArray()) {
        const auto path = item.toObject().value("path").toString();
        if (!current.remove(path)) return failure("conflict");
        const auto identity = Files::identity(path);
        if (identity.isEmpty() || identity.toHex() != item.toObject().value("identity").toString().toLatin1())
            return failure("conflict");
        changes.append({Files::Action::Erase, path, {}, identity});
    }
    return fileResult(Files::apply(changes));
}

QJsonObject undo(const QJsonArray &steps) {
    using Files::Action;
    if (steps.isEmpty()) return failure("invalid");
    QList<Files::Change> changes;
    for (const auto &step : steps) {
        const auto item = step.toObject();
        const auto path = item.value("path").toString();
        const auto to = item.value("destination").toString();
        const auto kind = item.value("kind").toString();
        if (item.size() != 4 || !item.value("destination").isString()
            || !QDir::isAbsolutePath(path) || QDir::cleanPath(path) != path || path.contains(QChar::Null)
            || to.contains(QChar::Null) || (kind != "trash" && (!QDir::isAbsolutePath(to) || QDir::cleanPath(to) != to)))
            return failure("invalid");
        Action action;
        if (kind == "move") action = Action::Move;
        else if (kind == "restore" && trashFolders().contains(QFileInfo(path).absolutePath())) action = Action::Restore;
        else if (kind == "trash" && to.isEmpty()) action = Action::Trash;
        else return failure("invalid");
        const auto expected = Files::identity(path);
        if (expected.isEmpty() || expected.toHex() != item.value("identity").toString().toLatin1())
            return failure("conflict");
        changes.append({action, path, to, expected});
    }
    return fileResult(Files::apply(changes));
}

QJsonObject change(const QString &operation, const QJsonObject &params) {
    using Files::Action;
    static const QHash<QString, Action> actions{
        {"files.mkdir", Action::NewFolder}, {"files.create", Action::NewFile}, {"files.copy", Action::Copy},
        {"files.move", Action::Move}, {"files.erase", Action::Erase}, {"files.link", Action::Link}, {"files.trash", Action::Trash},
        {"trash.restore", Action::Restore}, {"trash.erase", Action::Erase},
        {"archive.create", Action::Compress}, {"archive.extract", Action::Extract},
        {"archive.test", Action::TestArchive}, {"archive.update", Action::UpdateArchive}};
    if (!actions.contains(operation))
        return failure("unknown");
    const auto from = params.value("path").toString();
    const auto to = params.value("destination").toString();
    Files::Change item{actions.value(operation), from, to};
    if (operation.startsWith("trash.")) {
        const auto dir = QFileInfo(from).absolutePath();
        if (!trashFolders().contains(dir) || QDir::cleanPath(from) != from)
            return failure("invalid");
        if (item.action == Action::Restore && to.isEmpty()) {
            for (const auto &entry : scan({recycleBin}, true))
                if (entry.path() == from) item.to = entry.original;
            if (item.to.isEmpty())
                return failure("invalid");
        }
    }
    if (params.contains("replace")) {
        item.replace = Files::identity(to);
        if (item.replace.isEmpty() || !QFileInfo(to).isFile() || item.replace.toHex() != params.value("replace").toString().toLatin1())
            return failure("conflict");
    }
    if (item.isArchive()) {
        const auto conflict = params.value("conflict").toString();
        if (conflict == "skip") item.archive.conflict = Files::Conflict::Skip;
        if (conflict == "replace") item.archive.conflict = Files::Conflict::ReplaceFiles;
        item.members = strings(params.value("members"));
        item.passphrase = params.value("password").toString().toUtf8();
        item.compressionLevel = params.value("level").toInt(-1);
        item.archive.verify = params.value("verify").toBool(true);
        item.archive.encryptNames = params.value("encryptNames").toBool();
        item.archive.solid = params.value("solid").toBool(true);
        item.archive.volumeSize = params.value("volumeSize").toInteger();
        item.archive.remove = strings(params.value("remove"));
        item.archive.renameFrom = params.value("renameFrom").toString();
        item.archive.renameTo = params.value("renameTo").toString();
        if (item.compressionLevel < -1 || item.compressionLevel > 9 || item.archive.volumeSize < 0
            || (item.archive.volumeSize && item.archive.volumeSize < 65536))
            return failure("invalid");
        if (item.action == Action::Compress) {
            if (item.members.isEmpty() || !Archives::extensions().contains(Archives::suffix(to)))
                return failure("invalid");
            item.from = item.members.first();
        }
        if (item.action == Action::Extract && QFileInfo(to).isDir())
            item.action = Action::ExtractHere;
    }
    if (item.action != Action::NewFolder && item.action != Action::NewFile) {
        item.expected = Files::identity(item.from);
        if (item.expected.isEmpty()) return failure("conflict");
    }
    if (operation == "files.erase" && (!params.value("confirm").toBool()
            || params.value("expected").toString().toLatin1() != item.expected.toHex()))
        return failure("conflict");
    if (operation == "trash.erase" && !params.value("confirm").toBool())
        return failure("permission");
    Files::Result result;
    if (!controlJob().isEmpty()) {
        QPromise<Files::Result> progress;
        auto status = progress.future();
        progress.start();
        if (item.isArchive() && QFile::exists(controlJob() + ".pause"))
            status.setSuspended(true);
        Files::ArchiveActivity activity;
        auto worker = QtConcurrent::run([&] { return Files::apply({item}, &progress, &stopped, &activity); });
        QJsonObject last;
        while (!worker.isFinished()) {
            if (item.isArchive())
                status.setSuspended(!stopped && QFile::exists(controlJob() + ".pause"));
            QJsonObject state{{"value", status.progressValue()}, {"maximum", status.progressMaximum()},
                              {"text", status.progressText()}};
            if (item.isArchive()) {
                QMutexLocker guard(&activity.mutex);
                state.insert("paused", status.isSuspended());
                state.insert("member", activity.member);
                state.insert("done", activity.done);
                state.insert("total", activity.total);
                state.insert("phase", int(activity.phase));
            }
            if (state != last) {
                controlProgress(state);
                last = state;
            }
            QThread::msleep(150);
        }
        result = worker.result();
        progress.finish();
    } else {
        result = Files::apply({item}, nullptr, &stopped);
    }
    if (stopped && result.completed == 0) return failure("cancelled");
    auto output = fileResult(result);
    if (item.action == Action::Trash && !result.undo.isEmpty())
        output.insert("trashPath", result.undo.first().from);
    return output;
}

QJsonObject properties(const QString &path, const QJsonObject &args) {
    QStringList paths{path};
    paths.append(strings(args.value("additional")));
    paths.removeDuplicates();
    QList<Entry> entries;
    for (const auto &item : paths) {
        if (!Files::exists(item)) return failure("unknown");
        entries.append(fileEntry(QFileInfo(item)));
    }
    const auto identity = Files::identity(path);
    auto job = QtConcurrent::run(measureFiles, entries);
    job.waitForFinished();
    const auto totals = job.resultAt(job.resultCount() - 1);
    QJsonObject values{{"size", totals.bytes}, {"allocated", totals.allocated},
                       {"files", totals.files}, {"folders", totals.folders}};
    if (entries.size() > 1) return values;
    if (identity.isEmpty() || identity != Files::identity(path)) return failure("conflict");
    const auto &info = entries.first().file;
    values.insert("identity", QString::fromLatin1(identity.toHex()));
    values.insert("type", entries.first().type);
    values.insert("folder", info.isDir());
    values.insert("link", info.symLinkTarget());
    values.insert("owner", info.owner());
    values.insert("created", info.birthTime().toMSecsSinceEpoch());
    values.insert("modified", info.lastModified().toMSecsSinceEpoch());
    values.insert("accessed", info.lastRead().toMSecsSinceEpoch());
    if (!totals.dimensions.isEmpty()) {
        values.insert("width", totals.dimensions.width());
        values.insert("height", totals.dimensions.height());
    }
    return values;
}

QJsonObject usage(const QString &path, const QJsonObject &args) {
    const int depth = args.value("depth").toInt(1);
    if (depth < 1 || depth > 12) return failure("invalid");
    const auto tree = DiskUsage::scan(path, args.value("hidden").toBool(true));
    if (!tree || !tree->error.isEmpty() || tree->nodes.empty()) return failure("failed");
    const auto field = args.value("metric").toString();
    using DiskUsage::Metric;
    const auto metric = field == "files" ? Metric::Files : field == "age" ? Metric::Age : Metric::Size;
    const bool apparent = args.value("apparent").toBool();
    QJsonArray items;
    auto append = [&](int id, int level) {
        const auto &node = tree->nodes[id];
        items.append(QJsonObject{{"name", node.name}, {"path", tree->path(id)}, {"depth", level},
                                 {"allocated", node.allocated}, {"size", node.apparent}, {"files", node.files},
                                 {"folders", node.folders}, {"modified", node.modified}});
    };
    append(0, 0);
    const auto selected = rankedItems(*tree, 0, metric, apparent, args.value("filter").toString(),
                                      args.value("candidates").toBool());
    QList<int> pending = selected;
    for (int level = 1; level <= depth && !pending.isEmpty(); ++level) {
        QList<int> children;
        for (int id : std::as_const(pending)) {
            append(id, level);
            if (level < depth && tree->nodes[id].children)
                children.append(rankedItems(*tree, id, metric, apparent));
        }
        pending = std::move(children);
    }
    return {{"items", items}, {"unreadable", tree->unreadable}, {"skipped", tree->skipped}};
}

QJsonObject dispatch(const QString &operation, const QJsonObject &args) {
    if (operation == "packages.terminal" || operation == "packages.input")
        return packageTerminalControl(operation, args);
    if (operation.startsWith("apps.")) return appControl(operation, args);
    if (operation.startsWith("localsend.")) return localSendControl(operation, args);
    if (operation.startsWith("virustotal.")) return ClamAV::virusControl(operation, args);
    if (operation.startsWith("clamd.") || operation.startsWith("freshclam."))
        return ClamAV::configControl(operation.section('.', 0, 0), args);
    if (operation == "tailscale.legacy") return legacyTailscaleSettings(args);
    if (operation == "trash.properties") {
        QJsonArray volumes;
        for (const auto &[folder, mount, count, free] : trashVolumes())
            volumes.append(QJsonObject{{"path", folder}, {"mount", mount}, {"count", count}, {"free", free}});
        return {{"volumes", volumes}};
    }
    if (operation == "files.help") {
        QJsonArray shortcuts;
        for (const auto &[group, rows] : Explorer::shortcutGroups())
            for (const auto &[action, keys] : rows)
                shortcuts.append(QJsonObject{{"group", group}, {"action", action}, {"keys", keys}});
        return {{"shortcuts", shortcuts}};
    }
    if (operation == "files.settings" || operation == "files.configure")
        return options(args);
    if (operation == "files.list" || operation == "files.search" || operation == "files.drives" || operation == "trash.list")
        return listFiles(operation, args);
    const auto path = args.value("path").toString();
    if (operation == "files.paste") return paste(args);
    if (operation == "trash.empty") return emptyTrash(args);
    if (operation == "files.undo") return undo(args.value("steps").toArray());
    if (operation == "files.compressImage" || operation == "files.compressImages") {
        const bool batch = operation == "files.compressImages";
        const auto target = args.value("destination").toString();
        auto format = batch ? args.value("format").toString().toLatin1() : QFileInfo(target).suffix().toLower().toLatin1();
        if (format == "jpeg") format = "jpg";
        const auto quality = args.value("quality").toInt(82);
        const auto limit = args.value("maxEdge").toInt();
        if ((format != "jpg" && format != "webp" && format != "png") ||
            quality < 1 || quality > 100 || limit < 0 || limit > 32768)
            return failure("invalid");
        if (batch) {
            const auto paths = strings(args.value("paths"));
            if (paths.isEmpty() || QSet<QString>(paths.begin(), paths.end()).size() != paths.size())
                return failure("invalid");
            QJsonArray created, errors;
            for (const auto &source : paths) {
                if (stopped) break;
                QString output;
                const auto error = Preview::writePicture(source, format, quality, limit, output);
                if (error.isEmpty()) created.append(output);
                else errors.append(QJsonObject{{"path", source}, {"detail", error}});
                controlProgress({{"value", created.size() + errors.size()}, {"maximum", paths.size()}, {"created", created}});
            }
            QJsonObject result{{"created", created}, {"errors", errors}};
            if (stopped || !errors.isEmpty()) result.insert("error", stopped ? "cancelled" : "failed");
            return result;
        }
        if (!QDir::isAbsolutePath(target)) return failure("invalid");
        if (Files::exists(target)) return failure("conflict");
        QString output;
        const auto error = Preview::writePicture(path, format, quality, limit, output, target);
        if (!error.isEmpty()) return failure("failed", error);
        return {{"created", output}};
    }
    if (operation == "files.properties") return properties(path, args);
    if (operation == "files.usage") return usage(path, args);
    if (operation == "files.preview") return Preview::read(path, args);
    if (operation == "archive.preview") {
        QTemporaryDir temp;
        if (!temp.isValid()) return failure("unavailable");
        const auto name = args.value("member").toString();
        if (name.isEmpty() || name.startsWith('/') || name.split('/').contains("..")) return failure("invalid");
        const auto target = temp.filePath("view");
        Files::Change request{Files::Action::Extract, path, target};
        request.members = {name};
        request.passphrase = args.value("password").toString().toUtf8();
        const auto result = Files::apply({request});
        if (result.completed != 1) return failure("failed", result.error);
        const QFileInfo file(target, name);
        if (file.isSymLink() || !file.canonicalFilePath().startsWith(QDir(target).canonicalPath() + "/"))
            return failure("invalid");
        return Preview::read(file.filePath(), args);
    }
    if (operation == "archive.formats")
        return {{"formats", QJsonArray::fromStringList(Archives::formats())}};
    if (operation == "archive.list") {
        const auto listing = Archives::list(path, &stopped, args.value("password").toString().toUtf8());
        if (!listing.error.isEmpty()) return failure("failed", listing.error);
        QJsonArray items;
        const auto filter = args.value("filter").toString();
        for (const auto &entry : listing.items) {
            if (!entry.path.contains(filter, Qt::CaseInsensitive)) continue;
            items.append(QJsonObject{{"path", entry.path}, {"folder", entry.directory}, {"size", entry.size},
                                     {"packed", entry.packed}, {"encrypted", entry.encrypted}, {"link", entry.link},
                                     {"method", entry.method}, {"crc", entry.crc}, {"modified", entry.modified}});
        }
        return {{"items", items}, {"encrypted", listing.encrypted}, {"encryptedNames", listing.encryptedNames}};
    }
    if (operation.startsWith("clamav."))
        return ClamAV::control(operation, args);
    return change(operation, args);
}
}

int runControl(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Language language;
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly)) return 1;
    const auto request = QJsonDocument::fromJson(input.readAll()).object();
    const auto operation = request.value("action").toString();
    const auto job = request.value("job").toString();
    if (job.size() == 32 && QRegularExpression("^[a-f0-9]{32}$").match(job).hasMatch()) {
        const auto state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation);
        const auto path = state + "/omarchy/luna-control/jobs/" + job;
        if (!state.isEmpty() && QFileInfo(path + ".lock").isFile()) jobPath = path;
    }
    if (operation.startsWith("archive.") || operation == "files.copy" || operation == "files.compressImages")
        std::signal(SIGTERM, [](int) { stopped = true; });
    const auto result = request.value("version").toInt() == 1
        ? dispatch(operation, request.value("arguments").toObject()) : failure("version");
    const auto output = QJsonDocument(QJsonObject{{"version", 1}, {"result", result}}).toJson(QJsonDocument::Compact);
    return fwrite(output.constData(), 1, output.size(), stdout) == size_t(output.size()) ? 0 : 1;
}
