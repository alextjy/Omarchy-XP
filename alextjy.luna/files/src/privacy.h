#pragma once

#include "age.h"
#include "cryptomator.h"
#include "veracrypt.h"

#include <optional>
#include <variant>

namespace Privacy {
using Action = std::variant<std::monostate, Age::Action, Cryptomator::Action, VeraCrypt::Action>;

bool isVaultFolder(const QString &path);
std::optional<Action> openFile(const QString &path);

// An empty action opens the shared control panel, without installing anything.
Files::MountedDestination show(QWidget *parent, Action action, const QString &folder,
                               const QStringList &paths);
}
