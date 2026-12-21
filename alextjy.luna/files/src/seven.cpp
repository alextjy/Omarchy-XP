#include "archive_engine.h"

#include <Common/MyCom.h>
#include <Windows/PropVariant.h>
#include <7zip/Archive/IArchive.h>
#include <7zip/Common/LimitedStreams.h>
#include <7zip/IPassword.h>

#include <unistd.h>

STDAPI CreateArchiver(const GUID *clsid, const GUID *iid, void **object);

namespace Archives {
namespace {
using NWindows::NCOM::CPropVariant;
using namespace NArchive::NExtract;

constexpr qint64 epoch = 11644473600;
constexpr qint64 ticks = 10000000;

GUID handler(unsigned char id) {
    return {0x23170f69, 0x40c1, 0x278a, {0x10, 0, 0, 1, 0x10, id, 0, 0}};
}

// The SDK stores one UTF-16 code unit per wchar_t even on Unix.
std::wstring wide(const QString &text) {
    return {text.utf16(), text.utf16() + text.size()};
}

QString stringValue(const wchar_t *value) {
    QString text;
    if (value)
        while (*value)
            text.append(QChar(ushort(*value++)));
    return text;
}

HRESULT password(const QByteArray &bytes, BSTR *result) {
    *result = nullptr;
    if (bytes.isEmpty())
        return E_ABORT;
    *result = SysAllocString(wide(QString::fromUtf8(bytes)).c_str());
    return *result ? S_OK : E_OUTOFMEMORY;
}

QString invalid() {
    return QObject::tr("Invalid compressed file.");
}

class Input final : public IInStream, public CMyUnknownImp {
    Z7_COM_UNKNOWN_IMP_2(ISequentialInStream, IInStream)
public:
    explicit Input(Task &task) : task(task) {}

    bool open(const Source &source) {
        link = source.link;
        length = source.info.st_size;
        return !link.isEmpty() || openRegular(file, source.file, &source.info);
    }

    bool open(const QString &path, bool split = false) {
        if (!openRegular(file, path))
            return false;
        length = file.size();
        if (split && length > 0) {
            base = path.chopped(4);
            partSize = length;
            for (int index = 2; !task.canceled(); ++index) {
                const QFileInfo part(volumeName(base, index));
                if (!part.exists()) {
                    nextPart = part.fileName();
                    break;
                }
                if (!part.isFile() || part.isSymLink() || part.size() > partSize || length % partSize
                    || part.size() <= 0 || length > INT64_MAX - part.size())
                    return false;
                length += part.size();
            }
        }
        return true;
    }

    QString nextPart;

    HRESULT Read(void *data, UInt32 size, UInt32 *processed) noexcept override {
        if (processed)
            *processed = 0;
        if (task.canceled())
            return E_ABORT;
        if (position >= length || !size)
            return S_OK;
        qint64 count = qMin<qint64>(size, length - position);
        if (!link.isEmpty()) {
            memcpy(data, link.constData() + position, count);
        } else {
            qint64 local = position;
            if (partSize) {
                const int index = int(position / partSize) + 1;
                if (index != current && !openRegular(file, volumeName(base, index)))
                    return E_FAIL;
                current = index;
                local %= partSize;
            }
            if (file.pos() != local && !file.seek(local))
                return E_FAIL;
            count = file.read(static_cast<char *>(data), count);
            if (count <= 0)
                return E_FAIL;
        }
        position += count;
        if (processed)
            *processed = UInt32(count);
        return S_OK;
    }

    HRESULT Seek(Int64 offset, UInt32 origin, UInt64 *result) noexcept override {
        qint64 next;
        const qint64 start = origin == SEEK_SET ? 0 : (origin == SEEK_CUR ? position : length);
        if (origin > SEEK_END || __builtin_add_overflow(start, offset, &next) || next < 0)
            return E_INVALIDARG;
        position = next;
        if (result)
            *result = position;
        return S_OK;
    }

private:
    Task &task;
    QFile file;
    QByteArray link;
    QString base;
    qint64 position = 0, length = 0, partSize = 0;
    int current = 1;
};

class Output final : public IOutStream, public CMyUnknownImp {
    Z7_COM_UNKNOWN_IMP_2(ISequentialOutStream, IOutStream)
public:
    Output(const QString &path, qint64 limit, Task &task)
        : path(path), limit(limit), task(task) {}

    // 7z writes data sequentially and returns to the first volume to patch
    // the header. Keep only the currently addressed volume open.
    HRESULT Write(const void *data, UInt32 size, UInt32 *processed) noexcept override {
        if (processed)
            *processed = 0;
        if (position > INT64_MAX - size)
            return E_FAIL;
        auto *buffer = static_cast<const char *>(data);
        while (size) {
            if (task.canceled())
                return E_ABORT;
            const auto part = limit ? position / limit : 0;
            const auto local = limit ? position % limit : position;
            if (part >= INT_MAX - 2 || !selectPart(int(part) + 1))
                return E_FAIL;
            if (file.pos() != local && !file.seek(local))
                return E_FAIL;
            const auto count = limit ? qMin<qint64>(size, limit - local) : size;
            if (file.write(buffer, count) != count)
                return E_FAIL;
            position += count;
            length = qMax(length, position);
            buffer += count;
            size -= count;
            if (processed)
                *processed += count;
        }
        return S_OK;
    }

    HRESULT Seek(Int64 offset, UInt32 origin, UInt64 *result) noexcept override {
        const qint64 start = origin == SEEK_SET ? 0 : (origin == SEEK_CUR ? position : length);
        qint64 next;
        if (origin > SEEK_END || __builtin_add_overflow(start, offset, &next) || next < 0)
            return E_INVALIDARG;
        position = next;
        if (result)
            *result = next;
        return S_OK;
    }

    HRESULT SetSize(UInt64 size) noexcept override {
        if (size > INT64_MAX)
            return E_INVALIDARG;
        if (size == UInt64(length))
            return S_OK;
        // Only the single-file ZIP writer resizes the stream.
        if (limit)
            return E_NOTIMPL;
        if (!selectPart(1) || !file.resize(size))
            return E_FAIL;
        length = size;
        return S_OK;
    }

    QString finish() {
        if (file.error() != QFileDevice::NoError || (file.isOpen() && !file.flush()))
            return file.errorString();
        if (limit)
            task.volumes = last;
        return {};
    }

private:
    bool selectPart(int index) {
        if (index == current)
            return true;
        if (file.isOpen()) {
            if (!file.flush())
                return false;
            file.close();
        }
        if (index > last + 1)
            return false;
        file.setFileName(limit ? volumeName(path, index) : path);
        const auto mode = index > last ? QIODevice::NewOnly : QIODevice::ExistingOnly;
        if (!file.open(QIODevice::ReadWrite | mode))
            return false;
        current = index;
        last = qMax(last, index);
        return true;
    }

    const QString path;
    const qint64 limit;
    Task &task;
    QFile file;
    qint64 position = 0;
    qint64 length = 0;
    int current = 0;
    int last = 0;
};

class Pack final : public IArchiveUpdateCallback, public ICryptoGetTextPassword2, public CMyUnknownImp {
    Z7_COM_UNKNOWN_IMP_2(IArchiveUpdateCallback, ICryptoGetTextPassword2)
public:
    Pack(const QList<Source> &sources, const QByteArray &key, Task &task,
         IInArchive *reader, const QList<Existing> &kept)
        : sources(sources), key(key), task(task), reader(reader), kept(kept) {}

    HRESULT SetTotal(UInt64 size) noexcept override {
        total = size;
        return S_OK;
    }
    HRESULT SetCompleted(const UInt64 *done) noexcept override {
        if (done && total)
            task.report(*done, total);
        return task.canceled() ? E_ABORT : S_OK;
    }
    HRESULT CryptoGetTextPassword2(Int32 *defined, BSTR *result) noexcept override {
        *defined = !key.isEmpty();
        *result = nullptr;
        return key.isEmpty() ? S_OK : password(key, result);
    }
    HRESULT GetUpdateItemInfo(UInt32 index, Int32 *data, Int32 *properties, UInt32 *oldIndex) noexcept override {
        if (task.canceled())
            return E_ABORT;
        const bool added = index >= kept.size();
        if (data)
            *data = added;
        if (properties)
            *properties = added || !kept.at(index).newPath.isEmpty();
        if (oldIndex)
            *oldIndex = added ? UInt32(-1) : kept.at(index).index;
        return S_OK;
    }
    HRESULT GetProperty(UInt32 index, PROPID id, PROPVARIANT *result) noexcept override {
        CPropVariant value;
        if (index < kept.size()) {
            const auto &old = kept.at(index);
            if (id != kpidPath || old.newPath.isEmpty())
                return reader->GetProperty(old.index, id, result);
            value = wide(old.newPath).c_str();
            value.Detach(result);
            return S_OK;
        }
        const auto &source = sources.at(index - kept.size());
        const auto &info = source.info;
        switch (id) {
        case kpidPath: value = wide(source.name).c_str(); break;
        case kpidIsDir: value = bool(S_ISDIR(info.st_mode)); break;
        case kpidIsAnti: value = false; break;
        case kpidSize: value = UInt64(info.st_size); break;
        case kpidAttrib:
            value = UInt32((info.st_mode << 16) | 0x8000 | (S_ISDIR(info.st_mode) ? 0x10 : 0x20));
            break;
        case kpidMTime: {
            const auto time = UInt64(info.st_mtime + epoch) * ticks + info.st_mtim.tv_nsec / 100;
            value = FILETIME{UInt32(time), UInt32(time >> 32)};
            break;
        }
        }
        value.Detach(result);
        return S_OK;
    }
    HRESULT GetStream(UInt32 index, ISequentialInStream **result) noexcept override {
        *result = nullptr;
        if (index < kept.size() || index >= kept.size() + sources.size())
            return E_INVALIDARG;
        const auto &source = sources.at(index - kept.size());
        if (task.canceled())
            return E_ABORT;
        task.member(source.name);
        if (S_ISDIR(source.info.st_mode))
            return S_OK;
        auto *input = new Input(task);
        CMyComPtr<IInStream> stream(input);
        if (!input->open(source)) {
            error = QObject::tr("Cannot open %1.").arg(source.file);
            return E_FAIL;
        }
        *result = stream.Detach();
        return S_OK;
    }
    HRESULT SetOperationResult(Int32 status) noexcept override {
        return status == 0 ? S_OK : E_FAIL;
    }

    QString error;
private:
    const QList<Source> &sources;
    const QByteArray &key;
    Task &task;
    IInArchive *reader;
    const QList<Existing> &kept;
    UInt64 total = 0;
};

class Open final : public IArchiveOpenCallback, public IArchiveOpenVolumeCallback,
                   public ICryptoGetTextPassword, public CMyUnknownImp {
    Z7_COM_UNKNOWN_IMP_3(IArchiveOpenCallback, IArchiveOpenVolumeCallback, ICryptoGetTextPassword)
public:
    Open(const Files::Change &change, Task &task) : change(change), task(task) {}
    HRESULT SetTotal(const UInt64 *, const UInt64 *) noexcept override {
        return S_OK;
    }
    HRESULT SetCompleted(const UInt64 *, const UInt64 *) noexcept override {
        return task.canceled() ? E_ABORT : S_OK;
    }
    HRESULT CryptoGetTextPassword(BSTR *result) noexcept override {
        encryptedNames = true;
        return password(change.passphrase, result);
    }
    HRESULT GetProperty(PROPID id, PROPVARIANT *result) noexcept override {
        CPropVariant value;
        if (id == kpidName)
            value = wide(QFileInfo(change.from).fileName()).c_str();
        value.Detach(result);
        return S_OK;
    }
    HRESULT GetStream(const wchar_t *name, IInStream **result) noexcept override {
        *result = nullptr;
        const auto part = stringValue(name);
        if (!Files::validName(part) || task.canceled())
            return S_FALSE;
        auto *input = new Input(task);
        CMyComPtr<IInStream> stream(input);
        if (!input->open(QFileInfo(change.from).dir().filePath(part)))
            return S_FALSE;
        *result = stream.Detach();
        return S_OK;
    }

    bool encryptedNames = false;
private:
    const Files::Change &change;
    Task &task;
};

struct Member {
    Item item;
    UInt32 mode = 0;
    QByteArray target;
};

Member describe(IInArchive *reader, UInt32 index) {
    auto get = [=](PROPID id) {
        CPropVariant value;
        reader->GetProperty(index, id, &value);
        return value;
    };
    auto flag = [&](PROPID id) {
        const auto value = get(id);
        return value.vt == VT_BOOL && value.boolVal;
    };
    auto size = [&](PROPID id) -> qint64 {
        const auto value = get(id);
        return value.vt == VT_UI8 && value.uhVal.QuadPart <= INT64_MAX ? qint64(value.uhVal.QuadPart) : -1;
    };
    auto text = [&](PROPID id) {
        const auto value = get(id);
        return value.vt == VT_BSTR ? stringValue(value.bstrVal) : QString();
    };
    Member member{};
    auto &item = member.item;
    item.path = memberPath(text(kpidPath));
    item.directory = flag(kpidIsDir);
    item.size = size(kpidSize);
    item.packed = size(kpidPackSize);
    item.encrypted = flag(kpidEncrypted);
    item.method = text(kpidMethod);
    const auto crc = get(kpidCRC);
    if (crc.vt == VT_UI4)
        item.crc = QString::number(crc.ulVal, 16).rightJustified(8, '0').toUpper();
    const auto time = get(kpidMTime);
    if (time.vt == VT_FILETIME) {
        const auto value = (UInt64(time.filetime.dwHighDateTime) << 32) | time.filetime.dwLowDateTime;
        item.modified = qint64(value / ticks) - epoch;
    }
    const auto attr = get(kpidAttrib);
    if (attr.vt == VT_UI4 && (attr.ulVal & 0x8000))
        member.mode = attr.ulVal >> 16;
    member.target = text(kpidSymLink).toUtf8();
    item.link = S_ISLNK(member.mode) || !member.target.isEmpty();
    if (flag(kpidIsAnti) || !text(kpidHardLink).isEmpty() || !text(kpidCopyLink).isEmpty()
        || ((member.mode & S_IFMT) && !S_ISREG(member.mode) && !S_ISDIR(member.mode) && !item.link))
        item.path.clear();
    return member;
}

class Unpack final : public IArchiveExtractCallback, public ICryptoGetTextPassword,
                     public ISequentialOutStream, public CMyUnknownImp {
    Z7_COM_UNKNOWN_IMP_3(IArchiveExtractCallback, ICryptoGetTextPassword, ISequentialOutStream)
public:
    Unpack(const QList<Member> &members, const QByteArray &key, Disk *disk, Task &task)
        : members(members), key(key), disk(disk), task(task) {}

    HRESULT SetTotal(UInt64 size) noexcept override {
        total = size;
        return S_OK;
    }
    HRESULT SetCompleted(const UInt64 *done) noexcept override {
        if (done && total)
            task.report(*done, total);
        return task.canceled() ? E_ABORT : S_OK;
    }
    HRESULT CryptoGetTextPassword(BSTR *result) noexcept override {
        return password(key, result);
    }
    HRESULT GetStream(UInt32 index, ISequentialOutStream **result, Int32 mode) noexcept override {
        *result = nullptr;
        if (task.canceled())
            return E_ABORT;
        current = &members.at(index);
        if (mode != NAskMode::kSkip)
            task.member(current->item.path);
        writing = disk && mode == NAskMode::kExtract;
        offset = 0;
        if (!writing)
            return S_OK;
        const auto &item = current->item;
        target = current->target;
        if (!item.link && !begin())
            return E_FAIL;
        if (!item.directory) {
            *result = this;
            (*result)->AddRef();
        }
        return S_OK;
    }
    HRESULT PrepareOperation(Int32) noexcept override { return S_OK; }

    HRESULT Write(const void *data, UInt32 size, UInt32 *processed) noexcept override {
        if (processed)
            *processed = 0;
        if (task.canceled())
            return E_ABORT;
        if (current->item.link) {
            if (target.size() + size > 4096)
                error = unsafePath();
            else
                target.append(static_cast<const char *>(data), size);
        } else {
            error = disk->write(data, size, offset);
        }
        if (!error.isEmpty())
            return E_FAIL;
        offset += size;
        if (processed)
            *processed = size;
        return S_OK;
    }
    HRESULT SetOperationResult(Int32 status) noexcept override {
        if (status != NOperationResult::kOK) {
            error = current->item.encrypted || status == NOperationResult::kWrongPassword
                        ? task.passwordError() : invalid();
            return E_FAIL;
        }
        if (writing) {
            if (current->item.link && !begin())
                return E_FAIL;
            if (!current->item.directory && !current->item.link && current->item.size >= 0
                && offset != current->item.size)
                error = invalid();
            else
                error = disk->finish();
        }
        return error.isEmpty() ? S_OK : E_FAIL;
    }

    QString error;
private:
    bool begin() {
        const auto &item = current->item;
        Entry entry(archive_entry_new(), archive_entry_free);
        archive_entry_set_filetype(entry.get(), item.directory ? AE_IFDIR : (item.link ? AE_IFLNK : AE_IFREG));
        archive_entry_set_perm(entry.get(), current->mode ? current->mode & 0777 : (item.directory ? 0755 : 0644));
        if (item.modified)
            archive_entry_set_mtime(entry.get(), item.modified, 0);
        if (item.link) {
            if (target.contains('\0') || target.isEmpty()) {
                error = unsafePath();
                return false;
            }
            archive_entry_copy_symlink(entry.get(), target);
        } else if (item.size >= 0) {
            archive_entry_set_size(entry.get(), item.size);
        }
        error = disk->begin(entry.get(), item.path);
        return error.isEmpty();
    }
    const QList<Member> &members;
    const QByteArray &key;
    Disk *disk;
    Task &task;
    const Member *current = nullptr;
    QByteArray target;
    qint64 offset = 0;
    UInt64 total = 0;
    bool writing = false;
};

QString openSeven(const Files::Change &change, unsigned char format, CMyComPtr<IInArchive> &reader,
                  Listing *listing, Task &task) {
    const auto id = handler(format);
    if (CreateArchiver(&id, &IID_IInArchive, reinterpret_cast<void **>(&reader)) != S_OK)
        return invalid();
    auto *input = new Input(task);
    CMyComPtr<IInStream> stream(input);
    const auto source = QFileInfo(change.from).canonicalFilePath();
    if (!input->open(source, format == 7 && source.endsWith(".7z.001", Qt::CaseInsensitive)))
        return QObject::tr("Cannot open %1.").arg(change.from);
    auto *open = new Open(change, task);
    CMyComPtr<IArchiveOpenCallback> callback(open);
    const auto status = reader->Open(stream, nullptr, callback);
    if (listing)
        listing->encrypted = listing->encryptedNames = open->encryptedNames;
    CPropVariant errors;
    if (status == S_OK || !input->nextPart.isEmpty())
        reader->GetArchiveProperty(kpidErrorFlags, &errors);
    const auto flags = errors.vt == VT_UI4 ? errors.ulVal : 0;
    if (!input->nextPart.isEmpty() && (flags & kpv_ErrorFlags_UnexpectedEnd))
        return QObject::tr("The split archive is incomplete. Check volume %1.").arg(input->nextPart);
    if (status != S_OK)
        return open->encryptedNames ? task.passwordError() : invalid();
    if (flags)
        return invalid();

    return {};
}
}

// Read only the AppDir metadata. Resolve links inside the image, never on disk.
QJsonObject appImageMetadata(const QString &path, qint64 offset) {
    Task task;
    const auto size = QFileInfo(path).size();
    auto *input = new Input(task);
    CMyComPtr<IInStream> stream(input);
    if (offset <= 0 || offset >= size || !input->open(path))
        return {};
    auto *part = new CLimitedInStream;
    CMyComPtr<IInStream> image(part);
    part->SetStream(stream);
    const auto id = handler(0xD2); // SquashFS
    CMyComPtr<IInArchive> reader;
    CMyComPtr<IInArchiveGetStream> files;
    UInt32 count;
    if (part->InitAndSeek(offset, size - offset) != S_OK
        || CreateArchiver(&id, &IID_IInArchive, reinterpret_cast<void **>(&reader)) != S_OK
        || reader->Open(image, nullptr, nullptr) != S_OK
        || reader.QueryInterface(IID_IInArchiveGetStream, &files) != S_OK
        || reader->GetNumberOfItems(&count) != S_OK || count > 500000)
        return {};

    QHash<QString, UInt32> entries;
    QString desktop, icon;
    for (UInt32 index = 0; index < count; ++index) {
        CPropVariant value;
        if (reader->GetProperty(index, kpidPath, &value) != S_OK || value.vt != VT_BSTR)
            continue;
        const auto name = stringValue(value.bstrVal);
        entries.insert(name, index);
        if (!name.contains('/')) {
            if (name.endsWith(".desktop"))
                desktop = name;
            if (name.endsWith(".png"))
                icon = name;
        }
    }
    auto read = [&](QString name, UInt64 limit) -> QByteArray {
        for (int depth = 0; depth < 6 && entries.contains(name); ++depth) {
            const auto index = entries.value(name);
            CPropVariant size, mode;
            CMyComPtr<ISequentialInStream> data;
            if (reader->GetProperty(index, kpidSize, &size) != S_OK || size.vt != VT_UI8
                || size.uhVal.QuadPart > limit || reader->GetProperty(index, kpidPosixAttrib, &mode) != S_OK
                || mode.vt != VT_UI4 || files->GetStream(index, &data) != S_OK || !data)
                return {};
            QByteArray bytes(size.uhVal.QuadPart, Qt::Uninitialized);
            if (ReadStream_FALSE(data, bytes.data(), bytes.size()) != S_OK)
                return {};
            if (S_ISREG(mode.ulVal))
                return bytes;
            if (!S_ISLNK(mode.ulVal))
                return {};
            name = QDir::cleanPath(QFileInfo(name).dir().filePath(QString::fromUtf8(bytes)));
        }
        return {};
    };
    auto png = read(".DirIcon", 2097152);
    if (!png.startsWith("\x89PNG"))
        png = read(icon, 2097152);
    return {{"desktop", QString::fromUtf8(read(desktop, 65536))},
            {"icon", QString::fromLatin1(png.toBase64())}};
}

QString writeSeven(const Files::Change &change, const QList<Source> &sources, const QString &output,
                   Task &task, const QList<Existing> &kept) {
    const bool editing = change.action == Files::Action::UpdateArchive;
    const bool zip = editing && suffix(change.from) == ".zip";
    CMyComPtr<IInArchive> reader;
    CMyComPtr<IOutArchive> writer;
    if (editing) {
        const auto error = openSeven(change, zip ? 1 : 7, reader, nullptr, task);
        if (!error.isEmpty() || task.canceled())
            return error;
        // The update callback addresses old members by index. Check the
        // listing still belongs to this file before passing indices to the SDK.
        if (Files::identity(change.from) != change.expected)
            return QObject::tr("This item has changed since the operation.");
        if (reader.QueryInterface(IID_IOutArchive, &writer) != S_OK)
            return invalid();
    } else {
        const auto id = handler(7);
        if (CreateArchiver(&id, &IID_IOutArchive, reinterpret_cast<void **>(&writer)) != S_OK)
            return QObject::tr("Operation failed.");
    }
    CMyComPtr<ISetProperties> settings;
    if (writer.QueryInterface(IID_ISetProperties, &settings) != S_OK)
        return QObject::tr("Operation failed.");
    const UInt32 level = change.compressionLevel < 0 ? 5 : change.compressionLevel;
    if (zip) {
        const wchar_t *names[]{L"x", L"em"};
        CPropVariant values[]{level, L"AES256"};
        if (settings->SetProperties(names, values, std::size(values)) != S_OK)
            return QObject::tr("Invalid compression level.");
    } else {
        const wchar_t *names[]{L"x", L"he", L"s"};
        CPropVariant values[]{level, change.archive.encryptNames, change.archive.solid};
        if (settings->SetProperties(names, values, std::size(values)) != S_OK)
            return QObject::tr("Invalid compression level.");
    }
    auto *outputStream = new Output(output, change.archive.volumeSize, task);
    CMyComPtr<IOutStream> stream(outputStream);
    // Existing ZIP payloads can be copied verbatim, including their AES data.
    const auto key = zip && sources.isEmpty() ? QByteArray() : change.passphrase;
    auto *pack = new Pack(sources, key, task, reader, kept);
    CMyComPtr<IArchiveUpdateCallback> callback(pack);
    const auto status = writer->UpdateItems(stream, kept.size() + sources.size(), callback);
    if (task.canceled() || !pack->error.isEmpty())
        return pack->error;
    if (const auto error = outputStream->finish(); !error.isEmpty())
        return error;
    return status == S_OK ? QString() : QObject::tr("Operation failed.");
}

QString readSeven(const Files::Change &change, unsigned char format, Listing *listing, Disk *disk, Task &task) {
    CMyComPtr<IInArchive> reader;
    if (const auto error = openSeven(change, format, reader, listing, task); !error.isEmpty() || task.canceled())
        return error;
    UInt32 count;
    if (reader->GetNumberOfItems(&count) != S_OK)
        return invalid();
    QList<Member> members;
    QList<UInt32> indices;
    const QSet<QString> selection(change.members.cbegin(), change.members.cend());
    QSet<QString> remaining = selection;
    for (UInt32 index = 0; index < count && !task.canceled(); ++index) {
        if (index % 128 == 0)
            task.report(0, 0);
        const auto member = describe(reader, index);
        const auto &item = member.item;
        if (item.path.isEmpty() || item.path == ".")
            return unsafePath();
        if (listing) {
            listing->items.append(item);
            listing->encrypted |= item.encrypted;
            continue;
        }
        members.append(member);
        if (!selected(item.path, selection, &remaining))
            continue;
        if (item.encrypted && change.passphrase.isEmpty())
            return task.passwordError();
        indices.append(index);
    }
    if (listing || task.canceled())
        return {};
    if (!remaining.isEmpty())
        return QObject::tr("This item has changed since the operation.");
    if (indices.isEmpty())
        return {};
    auto *unpack = new Unpack(members, change.passphrase, disk, task);
    CMyComPtr<IArchiveExtractCallback> extractor(unpack);
    const auto result = reader->Extract(indices.constData(), indices.size(), !disk, extractor);
    if (!unpack->error.isEmpty() || task.canceled())
        return unpack->error;
    return result == S_OK ? QString() : invalid();
}
}
