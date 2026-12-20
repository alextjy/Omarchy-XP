#pragma once

#include <QStringList>

class QWidget;

namespace Age {
inline const QStringList extensions{".age", ".age.txt"};
qsizetype encryptedSuffix(const QString &name);
bool encryptedSelection(const QStringList &paths);

enum class Action { Panel, Encrypt, Decrypt, Keygen, Inspect };

void show(QWidget *parent, Action action, const QString &folder, const QStringList &paths = {});
}
