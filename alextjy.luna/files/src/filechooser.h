#pragma once

#include "catalog.h"
#include "scanjob.h"

#include <QDialog>

class AddressEdit;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QScrollArea;
class QToolButton;
class QTreeView;
class QVBoxLayout;

bool startFileChooserPortal();

class FileChooser final : public QDialog {
    Q_OBJECT
public:
    enum Mode { Open, Save, SaveFiles };
    FileChooser(Mode mode, const QString &title, const QVariantMap &options);
    bool valid() const { return mode != SaveFiles || !files.isEmpty(); }
    QVariantMap results() const;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    using Rule = QPair<uint, QString>;
    using Filter = QPair<QString, QList<Rule>>;
    using Option = QPair<QString, QString>;

    void buildBrowser(QVBoxLayout *layout, bool multiple);
    void addChoices(QVBoxLayout *layout, const QVariant &choices);
    QString currentFolder() const { return history.value(history.size() - 1); }
    bool canEnter(const QString &path);
    void navigate(QString path);
    void showFolder();
    void refresh();
    void newFolder();
    QStringList selection() const;
    void selected();
    void submit();
    void complete(const QStringList &paths);
    void warning(const QString &message);

    const Mode mode;
    const bool folders;
    Catalog *catalog = new Catalog(this);
    ScanJob scanner;
    QStringList history;
    QStringList files;
    QStringList uris;
    QList<Filter> filters;
    QList<QPair<QString, QWidget *>> choices;
    AddressEdit *address;
    QToolButton *back;
    QToolButton *up;
    QScrollArea *places;
    QTreeView *view;
    QCheckBox *hidden;
    QCheckBox *readOnly = nullptr;
    QComboBox *types = nullptr;
    QLineEdit *name;
    bool syncingName = false;
    QLabel *status;
};
