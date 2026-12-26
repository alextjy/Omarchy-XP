#include "package_browser.h"
#include "k1.h"
#include "operations.h"
#include "skin.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabBar>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

QString packageHelper(const QString &name) {
    return QDir::homePath() + "/.config/omarchy/plugins/alextjy.luna/" + name;
}

QString sourceTitle(const QString &source) {
    if (source == "Plugins")
        return QObject::tr("Plugins");
    return source == "AUR" ? QObject::tr("AUR / local") : source;
}

namespace {
enum Column { Name, Source, Version, Available, Size, Description };

class PackageRow final : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;

    bool operator<(const QTreeWidgetItem &other) const override {
        const int column = treeWidget()->sortColumn();
        if (column == Size) {
            const auto left = data(Size, Qt::UserRole);
            const auto right = other.data(Size, Qt::UserRole);
            if (left.isValid() != right.isValid())
                return left.isValid() == (treeWidget()->header()->sortIndicatorOrder() == Qt::AscendingOrder);
            if (left != right)
                return left.toLongLong() < right.toLongLong();
        } else if (text(column) != other.text(column)) {
            return text(column).compare(other.text(column), Qt::CaseInsensitive) < 0;
        }
        return text(Name) < other.text(Name);
    }
};

bool systemPackage(const QJsonObject &pkg) {
    return pkg["source"] == "Pacman" || pkg["source"] == "Omarchy";
}

bool repositoryPackage(const QJsonObject &pkg) {
    return systemPackage(pkg) && pkg["name"] != "omarchy-dev-checkout";
}

QString reportedSize(const QList<QJsonObject> &rows) {
    qint64 bytes = 0;
    int known = 0;
    for (const auto &pkg : rows) {
        if (pkg["sizeBytes"].isDouble()) {
            bytes += pkg["sizeBytes"].toInteger();
            ++known;
        }
    }
    if (!known)
        return {};
    return (known == rows.size() ? QObject::tr("Installed size %1") : QObject::tr("Known size %1"))
        .arg(QLocale().formattedDataSize(bytes, 2));
}

QToolButton *filterButton(QVBoxLayout *group, const QString &text, const QIcon &icon,
                          std::function<void()> action) {
    auto *button = Sidebar::link(group, text, "", std::move(action));
    button->setIcon(icon);
    button->setCheckable(true);
    button->setMinimumHeight(K1::navHeight);
    button->setStyleSheet(QStringLiteral("QToolButton#link:checked { color: %1; font-weight: 600;"
                                         " background: %2; border: none; border-left: %3px solid %4; }")
                              .arg(K1::activeText, K1::active, QString::number(K1::stripe), K1::accent));
    auto *row = new QHBoxLayout(button);
    row->setContentsMargins(0, 0, K1::inset, 0);
    auto *count = new QLabel;
    count->setAttribute(Qt::WA_TransparentForMouseEvents);
    count->setProperty("k1", "caption");
    row->addWidget(count, 0, Qt::AlignRight);
    return button;
}

void setCount(QToolButton *button, int count) {
    auto *label = button->findChild<QLabel *>();
    label->setText(count < 0 ? QString() : QString::number(count));
    button->ensurePolished();
    const int text = button->fontMetrics().horizontalAdvance(K1::buttonLabel(button->text()));
    const int leading = K1::inset + button->iconSize().width() + K1::gap;
    button->setMinimumWidth(leading + text + K1::gap + label->sizeHint().width() + K1::inset);
    button->setAccessibleDescription(label->text());
}

// libalpm links packages across all three Arch groups. Other managers have
// independent namespaces, including multiple installations of a mise tool.
QString key(QString source, const QString &name, const QString &version = {}) {
    if (source == "Omarchy" || source == "AUR")
        source = "Pacman";
    return source + '/' + name + (source == "mise" ? '/' + version : QString());
}

QString key(const QJsonObject &pkg) {
    return key(pkg["source"].toString(), pkg["name"].toString(), pkg["version"].toString());
}

// Search results may include the same name from more than one Arch repository.
QString rowId(const QJsonObject &pkg) {
    if (pkg["source"] == "AppImage" && pkg.contains("id"))
        return "AppImage:" + pkg["id"].toString();
    return pkg["source"].toString() + ':' + key(pkg);
}

QJsonObject selected(QTreeWidgetItem *item) {
    return item ? item->data(0, Qt::UserRole).toJsonObject() : QJsonObject();
}

QString updateSummary(const QJsonObject &pkg, bool multiple) {
    const auto fields = pkg["updateDetails"].toObject();
    const auto repository = fields["repository"].toString();
    QString origin = sourceTitle(pkg["source"].toString());
    if (!repository.isEmpty())
        origin += " / " + repository;
    const auto heading = multiple ? pkg["name"].toString() : QObject::tr("Update details");
    QString html = QString("<b style='color:%1'>").arg(K1::link) + heading.toHtmlEscaped() + "</b> &nbsp; "
                   + pkg["current"].toString().toHtmlEscaped() + QString(" → <b style='color:%1'>").arg(K1::success)
                   + pkg["available"].toString().toHtmlEscaped() + "</b>";
    if (multiple)
        return html + " &nbsp; · &nbsp; " + origin.toHtmlEscaped();

    QStringList info{origin};
    if (!fields["installedVersion"].toString().isEmpty())
        info << QObject::tr("Version") + " " + fields["installedVersion"].toString();
    if (!fields["downloadSize"].toString().isEmpty())
        info << QObject::tr("Download size") + " " + fields["downloadSize"].toString();
    if (!fields["installedSize"].toString().isEmpty())
        info << QObject::tr("Size after update") + " " + fields["installedSize"].toString();
    html += "<br>" + info.join("   ·   ").toHtmlEscaped();
    const auto description = fields["description"].toString(pkg["description"].toString());
    if (!description.isEmpty())
        html += "<br>" + description.toHtmlEscaped();
    if (!fields["website"].toString().isEmpty())
        html += "<br>" + QObject::tr("Website") + " " + fields["website"].toString().toHtmlEscaped();
    return html;
}

QString removalImpact(const QList<QJsonObject> &plan) {
    QSet<QString> removed;
    for (const auto &pkg : plan)
        removed.insert(key(pkg));
    QStringList impact;
    for (const QString field : {"requiredBy", "optionalFor"}) {
        QStringList names;
        for (const auto &pkg : plan) {
            const auto users = pkg[field].toArray();
            for (const auto &user : users) {
                if (!removed.contains(key(pkg["source"].toString(), user.toString())))
                    names << user.toString();
            }
        }
        names.removeDuplicates();
        names.sort(Qt::CaseInsensitive);
        if (!names.isEmpty()) {
            const auto label = field == "requiredBy" ? QObject::tr("Required by (%1)") : QObject::tr("Optional for (%1)");
            impact << label.arg(names.size()) + "\n" + names.join(", ");
        }
    }
    return impact.join("\n\n");
}

}

class PackageBrowser::DetailLabel final : public QLabel {
public:
    DetailLabel() {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    void display(const QString &value) {
        full = value;
        setAccessibleName(value);
        setToolTip(Qt::convertFromPlainText(value));
        updateText();
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QLabel::resizeEvent(event);
        updateText();
    }
private:
    void updateText() { setText(fontMetrics().elidedText(full, Qt::ElideRight, width())); }
    QString full;
};

QWidget *PackageBrowser::navigation() const { return sidebar; }

PackageBrowser::PackageBrowser() {
    icons = {{"", art("computer")}, {"Omarchy", art("omarchy")}, {"Pacman", art("archive")},
             {"AUR", art("programs")}, {"mise", art("settings")}, {"Plugins", art("config")},
             {"npm", art("folder")}, {"uv", art("app")}, {"Flatpak", art("download")},
             {"AppImage", art("programs")}};
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    auto *body = new QHBoxLayout(this);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    sidebar = K1::railArea();
    auto *panel = K1::railLayout(sidebar);
    tabs = K1::navigation();
    tabs->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    tabs->addTab(art("programs"), tr("Installed packages"));
    tabs->addTab(art("updates"), tr("Updates"));
    tabs->addTab(art("find"), tr("Find packages"));
    panel->addWidget(tabs);
    auto *group = K1::railGroup(panel, tr("Sources"));
    for (const auto &source : QStringList{""} + packageSources) {
        const auto label = source.isEmpty() ? tr("All sources") : sourceTitle(source);
        filters[source] = filterButton(group, label, icons[source], [this, source] { selectSource(source); });
    }
    reasonPane = new QWidget;
    panel->addWidget(reasonPane);
    auto *reasonLayout = new QVBoxLayout(reasonPane);
    reasonLayout->setContentsMargins(0, 0, 0, 0);
    group = K1::railGroup(reasonLayout, tr("Installation type"));
    auto addReason = [&](Reason type, const QString &text, const QString &icon) {
        reasons[type] = filterButton(group, text, art(icon), [this, type] {
            reason = type;
            filter();
        });
    };
    addReason(All, tr("All packages"), "programs");
    addReason(Explicit, tr("Explicit"), "app");
    addReason(Dependency, tr("Dependencies"), "folders");
    addReason(Orphan, tr("Orphans"), "folder");
    reasons[Orphan]->setToolTip(tr("Dependencies that Pacman lists as neither required nor optional."));
    panel->addStretch();
    body->addWidget(sidebar);

    auto *right = new QVBoxLayout;
    body->addLayout(right, 1);
    auto *banner = new QFrame;
    toolbar = K1::header(banner);
    right->addWidget(banner);
    pageTitle = new QLabel;
    pageTitle->setWordWrap(true);
    K1::headingLabel(pageTitle);
    toolbar->addWidget(pageTitle, 1);
    filterMenu = new QToolButton;
    filterMenu->setPopupMode(QToolButton::InstantPopup);
    filterMenu->setText(tr("Filter") + "  ▾");
    filterMenu->setAccessibleName(tr("Filter"));
    filterMenu->setCheckable(true);
    auto *menu = new QMenu(filterMenu);
    filterMenu->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        auto add = [menu](QToolButton *button) {
            if (button->isHidden()) return;
            const auto count = button->findChild<QLabel *>()->text();
            const auto label = count.isEmpty() ? button->text() : button->text() + " (" + count + ")";
            auto *action = menu->addAction(button->icon(), label, button, &QToolButton::click);
            action->setCheckable(true);
            action->setChecked(button->isChecked());
            action->setToolTip(button->toolTip());
        };
        menu->addSection(tr("Sources"));
        for (const auto &source : QStringList{""} + packageSources)
            add(filters[source]);
        if (page == Installed) {
            menu->addSection(tr("Installation type"));
            for (auto type : {All, Explicit, Dependency, Orphan})
                add(reasons[type]);
        }
    });
    toolbar->addWidget(filterMenu);
    term = new QLineEdit;
    term->addAction(art("find"), QLineEdit::LeadingPosition);
    term->setMaxLength(256);
    term->setClearButtonEnabled(true);
    term->setMinimumWidth(105);
    term->setMaximumWidth(245);
    term->setAccessibleName(tr("Search"));
    toolbar->addWidget(term, 1, Qt::AlignVCenter);
    search = new QPushButton(tr("Search"));
    toolbar->addWidget(search);
    addImage = new QToolButton;
    addImage->setText(tr("Install AppImage…"));
    addImage->setToolTip(addImage->text());
    addImage->setAccessibleName(addImage->text());
    addImage->setIcon(art("add"));
    toolbar->addWidget(addImage);
    connect(addImage, &QToolButton::clicked, this, [this] { chooseAppImage(false); });
    right->setSpacing(0);

    split = new QSplitter(Qt::Vertical);
    split->setChildrenCollapsible(false);
    split->setHandleWidth(4);
    right->addWidget(split, 1);
    list = new QWidget;
    auto *listLayout = new QVBoxLayout(list);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->setSpacing(0);
    split->addWidget(list);
    table = new QTreeWidget;
    table->setAccessibleName(tr("Package Manager"));
    table->setObjectName("packages");
    table->setRootIsDecorated(false);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->setUniformRowHeights(true);
    table->setFrameShape(QFrame::NoFrame);
    table->setHeaderLabels({tr("Name"), tr("Source"), tr("Installed"), tr("Available"), tr("Size"), tr("Description")});
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(Name, QHeaderView::Stretch);
    table->header()->setMinimumSectionSize(64);
    table->header()->setSectionResizeMode(Source, QHeaderView::ResizeToContents);
    table->setColumnWidth(Version, 112);
    table->setColumnWidth(Available, 112);
    table->setColumnWidth(Size, 112);
    table->headerItem()->setData(Size, Qt::InitialSortOrderRole, Qt::DescendingOrder);
    table->header()->setSectionResizeMode(Description, QHeaderView::Stretch);
    K1::rows(table, K1::row);
    table->setMinimumHeight(95);
    table->sortByColumn(0, Qt::AscendingOrder);
    table->setSortingEnabled(true);
    listLayout->addWidget(table);
    auto *blank = new QFrame;
    blank->setBackgroundRole(QPalette::Base);
    listLayout->addWidget(blank, 1);
    auto *message = new QVBoxLayout(blank);
    message->addStretch();
    empty = new QLabel;
    empty->setAlignment(Qt::AlignCenter);
    empty->setTextFormat(Qt::PlainText);
    empty->setWordWrap(true);
    message->addWidget(empty);
    findOnline = new QPushButton(art("find"), tr("Search available packages"));
    message->addWidget(findOnline, 0, Qt::AlignHCenter);
    message->addStretch();

    details = new QFrame;
    details->setObjectName("packageDetails");
    details->setProperty("k1", "footer");
    split->addWidget(details);
    auto *detail = new QVBoxLayout(details);
    detail->setContentsMargins(K1::inset, K1::gap, K1::inset, K1::gap);
    detail->setSpacing(K1::tight);
    detailHeader = new QBoxLayout(QBoxLayout::LeftToRight);
    detail->addLayout(detailHeader);
    auto *row = new QHBoxLayout;
    detailHeader->addLayout(row, 1);
    toggleDetails = new QToolButton;
    toggleDetails->setCheckable(true);
    toggleDetails->setAccessibleName(tr("Package details"));
    toggleDetails->setToolTip(tr("Package details"));
    connect(toggleDetails, &QToolButton::toggled, this, &PackageBrowser::fitPanes);
    row->addWidget(toggleDetails);
    back = new QPushButton(art("back"), tr("Back"));
    row->addWidget(back);
    title = new DetailLabel;
    K1::headingLabel(title);
    row->addWidget(title, 1);
    metadata = new QLabel;
    metadata->setTextFormat(Qt::PlainText);
    row->addWidget(metadata);
    auto *actions = new QHBoxLayout;
    detailHeader->addLayout(actions);
    install = new QPushButton(art("add"), tr("Install"));
    editImage = new QPushButton(art("settings"), tr("Edit settings…"));
    replaceImage = new QPushButton(art("folder"), tr("Update from file…"));
    upgrade = new QPushButton(art("updates"), tr("Update"));
    remove = new QPushButton(art("remove"), tr("Uninstall"));
    for (auto *button : {install, editImage, upgrade, replaceImage, remove})
        actions->addWidget(button);
    detailContent = new QWidget;
    auto *bodyLayout = new QVBoxLayout(detailContent);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(K1::tight);
    description = new DetailLabel;
    bodyLayout->addWidget(description);
    updateDetails = new QTextEdit;
    updateDetails->setObjectName("updateDetails");
    updateDetails->setAccessibleName(tr("Update details"));
    updateDetails->setReadOnly(true);
    updateDetails->setTabChangesFocus(true);
    bodyLayout->addWidget(updateDetails, 1);

    auto *trees = new QHBoxLayout;
    trees->setSpacing(K1::gap);
    bodyLayout->addLayout(trees, 1);
    dependencies = new QTreeWidget;
    dependents = new QTreeWidget;
    for (auto *tree : {dependencies, dependents}) {
        const QString field = tree == dependencies ? "depends" : "requiredBy";
        tree->setObjectName(field);
        tree->setMinimumHeight(70);
        tree->setUniformRowHeights(true);
        tree->setIndentation(15);
        tree->setExpandsOnDoubleClick(false);
        K1::rows(tree, K1::buttonHeight);
        tree->setHeaderLabels({{}, tr("Version")});
        tree->header()->setStretchLastSection(false);
        tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        tree->setColumnWidth(1, 95);
        tree->setToolTip(tr("Expand a dependency or double-click it to view its details."));
        trees->addWidget(tree, 1);
        connect(tree, &QTreeWidget::itemExpanded, this, [this, field](QTreeWidgetItem *item) {
            if (!item->childCount())
                addDependencies(item, field, selected(item));
        });
        connect(tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
            const auto pkg = selected(item);
            if (!pkg.isEmpty()) {
                history.append(pkg);
                showDetails();
            }
        });
    }
    detail->addWidget(detailContent, 1);
    split->setSizes({290, 210});
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 1);

    connect(tabs, &QTabBar::currentChanged, this, &PackageBrowser::selectPage);
    for (const int step : {-1, 1}) {
        const QKeySequence keys(step > 0 ? "Ctrl+Tab" : "Ctrl+Shift+Tab");
        new QShortcut(keys, this, [this, step] {
            tabs->setCurrentIndex((tabs->currentIndex() + step + tabs->count()) % tabs->count());
        });
    }
    connect(term, &QLineEdit::textChanged, this, [this] {
        toggleDetails->setChecked(false);
        if (views[page].text == term->text())
            return;
        views[page].text = term->text();
        if (page == Discover && !discovery.results.isEmpty()) {
            discovery = {};
            populate(false);
        } else {
            filter(true);
        }
    });
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this] {
        toggleDetails->setChecked(false);
        if (term->isHidden()) {
            addImage->setFocus();
        } else {
            term->setFocus();
            term->selectAll();
        }
    });
    connect(term, &QLineEdit::returnPressed, this, [this] {
        if (page == Discover)
            findPackages();
        else if (table->isVisible())
            table->setFocus();
        else if (findOnline->isVisible())
            findOnline->click();
    });
    connect(search, &QPushButton::clicked, this, &PackageBrowser::findPackages);
    connect(findOnline, &QPushButton::clicked, this, [this] {
        views[Discover].text = term->text().trimmed();
        tabs->setCurrentIndex(Discover);
        findPackages();
    });
    connect(table, &QTreeWidget::itemSelectionChanged, this, &PackageBrowser::selectionChanged);
    auto *copy = new QShortcut(QKeySequence::Copy, table);
    copy->setContext(Qt::WidgetShortcut);
    connect(copy, &QShortcut::activated, this, &PackageBrowser::copyNames);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        auto *item = table->itemAt(pos);
        if (!item)
            return;
        if (!item->isSelected())
            table->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (history.size() > 1) {
            history.clear();
            selectionChanged();
        }
        QMenu menu(this);
        menu.addAction(art("copy"), tr("Copy package name"), QKeySequence::Copy, this, &PackageBrowser::copyNames);
        menu.addSeparator();
        for (auto *button : {install, editImage, upgrade, replaceImage, remove}) {
            if (button->isVisible())
                menu.addAction(button->icon(), button->text(), button, &QPushButton::click)->setEnabled(button->isEnabled());
        }
        menu.exec(table->viewport()->mapToGlobal(pos));
    });
    connect(back, &QPushButton::clicked, this, [this] {
        if (history.size() < 2)
            return;
        history.removeLast();
        showDetails();
    });
    back->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Left));
    connect(install, &QPushButton::clicked, this, [this] { manage("install"); });
    connect(editImage, &QPushButton::clicked, this, &PackageBrowser::editAppImage);
    connect(replaceImage, &QPushButton::clicked, this, [this] { chooseAppImage(true); });
    connect(remove, &QPushButton::clicked, this, [this] { manage("remove"); });
    connect(upgrade, &QPushButton::clicked, this, [this] { manage("update"); });
    connectQuery(inventory, false);
    connectQuery(lookup, true);
    selectPage(Installed);
}

PackageBrowser::~PackageBrowser() {
    inventory.disconnect(this);
    lookup.disconnect(this);
}

void PackageBrowser::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    fitPanes();
}

void PackageBrowser::fitPanes() {
    const bool narrow = width() < 700;
    const auto shape = narrow ? QTabBar::RoundedNorth : QTabBar::RoundedWest;
    if (tabs->shape() != shape) {
        const bool focused = tabs->hasFocus();
        tabs->setShape(shape);
        if (narrow)
            toolbar->insertWidget(0, tabs, 1);
        else
            static_cast<QVBoxLayout *>(sidebar->widget()->layout())->insertWidget(0, tabs);
        tabs->show();
        if (focused)
            tabs->setFocus();
    }
    toolbar->setContentsMargins(narrow ? K1::tight : K1::pad, narrow ? K1::tight : K1::inset, narrow ? K1::tight : K1::pad, narrow ? K1::tight : K1::inset);
    toolbar->setSpacing(narrow ? K1::tight : K1::gap);
    sidebar->setVisible(!narrow);
    pageTitle->setVisible(!narrow);
    filterMenu->setVisible(narrow);
    filterMenu->setToolButtonStyle(width() < 560 ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
    const bool filePicker = channel == "AppImage" && page == Discover;
    addImage->setToolButtonStyle(filePicker || width() >= 900 ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    const bool stackActions = !editImage->isHidden() && width() < 620;
    detailHeader->setDirection(stackActions ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    metadata->setVisible((stackActions || width() >= 860 || editImage->isHidden())
                         && (page != Updates || width() >= 640));
    if (page != Discover) {
        term->setToolTip(tr("Filter packages (Ctrl+F)"));
        term->setPlaceholderText(width() < 780 ? tr("Filter") : term->toolTip());
    }

    // A small splitter can leave neither the selection nor its dependencies
    // readable. Keep package actions available while switching between them.
    const bool shortView = height() < (page == Updates ? 310 : 270) && !selection.isEmpty();
    const bool expanded = shortView && toggleDetails->isChecked();
    list->setVisible(!expanded);
    table->setMinimumHeight(shortView ? 60 : 95);
    toggleDetails->setVisible(shortView);
    toggleDetails->setArrowType(expanded ? Qt::DownArrow : Qt::UpArrow);
    detailContent->setVisible(!shortView || expanded);
    const int lines = expanded ? 2 : height() < 400 ? 3 : 4;
    updateDetails->setMinimumHeight(updateDetails->fontMetrics().lineSpacing() * lines + 12);
    for (auto *tree : {dependencies, dependents})
        tree->setMinimumHeight(expanded ? 46 : 70);
    details->layout()->activate();
    const bool trees = !dependencies->isHidden() || !dependents->isHidden();
    const bool scrollable = trees || !updateDetails->isHidden();
    const int maximum = expanded || (!shortView && scrollable) ? QWIDGETSIZE_MAX : details->layout()->sizeHint().height();
    if (details->maximumHeight() != maximum) {
        details->setMaximumHeight(maximum);
        split->refresh();
    }
}

void PackageBrowser::connectQuery(QProcess &process, bool searching) {
    auto finish = [this, &process, searching](bool ok) {
        const auto data = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        const auto error = QString::fromUtf8(process.readAllStandardError()).trimmed().left(500);
        auto result = data;
        if (!ok || data.isEmpty())
            result = {{"error", error.isEmpty() ? tr("Could not load packages.") : error}};
        if (!searching) {
            local = result;
            if (!channel.isEmpty() && !local.contains(channel) && !local.contains("error")) {
                channel.clear();
                discovery.results = {};
                updateSearch();
            }
            indexPackages();
        } else if (matchesSearch()) {
            discovery.results = result;
        }
        if (searching && page != Discover)
            filter();
        else
            populate();
    };
    connect(&process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(code == 0 && status == QProcess::NormalExit);
    });
    connect(&process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
}

bool PackageBrowser::loading() const {
    return inventory.state() != QProcess::NotRunning || lookup.state() != QProcess::NotRunning;
}

int PackageBrowser::installedCount() const {
    return packages.size();
}

void PackageBrowser::refresh() {
    imageOptions.reset();
    if (inventory.state() == QProcess::NotRunning) {
        inventory.start("python3", {"-B", packageHelper("packages.py"), "installed"}, QIODevice::ReadOnly);
        filter();
    }
}

void PackageBrowser::setReport(QJsonObject data) {
    data.remove("checkedAt");
    if (report == data)
        return;
    report = std::move(data);
    indexPackages();
    populate();
}

void PackageBrowser::enableUpdates(bool enabled) {
    canUpdate = enabled;
    upgrade->setEnabled(enabled && !local.isEmpty() && !local.contains("error"));
}

void PackageBrowser::selectSource(const QString &source) {
    channel = source;
    updateSearch();
    if (page == Discover && !discovery.results.isEmpty() && !matchesSearch()) {
        discovery = {};
        populate(false);
    } else {
        filter();
    }
}

void PackageBrowser::rememberList() {
    auto &state = views[page];
    state.current = rowId(selected(table->currentItem()));
    state.scroll = table->verticalScrollBar()->value();
    state.column = table->sortColumn();
    state.order = table->header()->sortIndicatorOrder();
    state.selected.clear();
    for (const auto &pkg : std::as_const(selection))
        state.selected.insert(rowId(pkg));
}

void PackageBrowser::selectPage(int index) {
    rememberList();
    toggleDetails->setChecked(false);
    page = Page(index);
    pageTitle->setText(tabs->tabText(index));
    const auto &state = views[page];
    term->setText(state.text);
    if (page == Discover && channel == "Omarchy")
        channel = "Pacman";
    if (page == Discover && !discovery.results.isEmpty() && !matchesSearch())
        discovery = {};
    reasonPane->setVisible(page == Installed);
    table->setColumnHidden(Size, page == Discover);
    table->setColumnHidden(Description, page != Discover);
    table->sortByColumn(state.column, state.order);
    updateSearch();
    populate(false);
}

void PackageBrowser::updateSearch() {
    const bool filePicker = page == Discover && channel == "AppImage";
    addImage->setVisible(page != Updates && (channel.isEmpty() || channel == "AppImage"));
    term->setVisible(!filePicker);
    search->setVisible(page == Discover && !filePicker);
    if (filePicker) {
        addImage->setFocus();
        return;
    }
    if (page != Discover)
        return;
    term->setToolTip({});
    if (channel == "Plugins")
        term->setPlaceholderText(tr("HTTPS Git URL"));
    else if (channel == "uv")
        term->setPlaceholderText(tr("Exact PyPI tool name"));
    else
        term->setPlaceholderText(tr("Package name or keyword"));
    term->setFocus();
    term->selectAll();
}

bool PackageBrowser::matchesSearch() const {
    return discovery.text == views[Discover].text.trimmed()
        && (discovery.source.isEmpty() || discovery.source == channel);
}

void PackageBrowser::findPackages() {
    if (page != Discover || channel == "AppImage" || !search->isEnabled())
        return;
    discovery = {term->text().trimmed(), channel, {}};
    lookup.start("python3", {"-B", packageHelper("packages.py"), "search", discovery.source, discovery.text},
                 QIODevice::ReadOnly);
    populate(false);
}

void PackageBrowser::indexPackages() {
    packages.clear();
    updates.clear();
    for (const auto &source : packageSources) {
        const auto items = local.value(source).toObject().value("items").toArray();
        for (const auto &item : items) {
            auto pkg = item.toObject();
            pkg.insert("source", source);
            packages.insert(key(pkg), pkg);
        }
    }
    for (const auto &source : packageSources) {
        const auto group = report.value(source).toObject();
        const auto available = group.value("items").toArray();
        const auto metadata = group.value("details").toArray();
        for (qsizetype i = 0; i < available.size(); ++i) {
            const auto row = available.at(i).toArray();
            QJsonObject pkg{{"name", row[0]}, {"source", source}, {"version", row[1]}};
            const auto id = key(pkg);
            const auto installed = packages.value(id);
            if (source == "AppImage" && !local.isEmpty()
                && (installed["version"] != row[1] || !installed["updatable"].toBool()))
                continue;
            if (installed["source"] == source)
                pkg = installed;
            // Flatpak can report a commit change within the same version.
            // Keep the inventory version for commands and the report pair for display.
            pkg.insert("current", row[1]);
            pkg.insert("available", row[2]);
            if (metadata.size() == available.size())
                pkg.insert("updateDetails", metadata.at(i).toObject());
            updates.insert(id, pkg);
            if (installed["source"] == source)
                packages[id] = pkg;
        }
    }
    tabs->setTabText(Updates, tr("Updates (%1)").arg(updates.size()));
}

void PackageBrowser::populate(bool restore) {
    const QSignalBlocker block(table);
    if (restore)
        rememberList();
    else
        history.clear();
    const auto &state = views[page];
    table->setSortingEnabled(false);
    table->clear();
    errors.clear();
    for (const auto &source : packageSources) {
        const bool available = corePackageSources.contains(source) || local.contains(source) || report.contains(source);
        filters[source]->setVisible(available && (page != Discover || source != "Omarchy"));
        for (const auto &data : {local, report, page == Discover ? discovery.results : QJsonObject()}) {
            const auto error = data[source].toObject()["error"].toString();
            if (!error.isEmpty())
                errors << sourceTitle(source) + " · " + error;
        }
    }
    if (local.contains("error"))
        errors << local.value("error").toString();
    if (page == Discover && discovery.results.contains("error"))
        errors << discovery.results.value("error").toString();

    auto addRow = [&](const QJsonObject &pkg) {
        const auto source = pkg["source"].toString();
        const auto available = pkg["available"].toString();
        const auto version = page == Updates ? pkg["current"].toString() : pkg["version"].toString();
        auto *row = new PackageRow(table, {pkg["name"].toString(), sourceTitle(source), version,
                                           available, pkg["size"].toString(), pkg["description"].toString()});
        row->setIcon(Name, source == "AppImage" && pkg.contains("icon") ? QIcon(pkg["icon"].toString()) : icons[source]);
        row->setData(Name, Qt::UserRole, pkg);
        row->setTextAlignment(Size, Qt::AlignRight | Qt::AlignVCenter);
        if (pkg["sizeBytes"].isDouble())
            row->setData(Size, Qt::UserRole, pkg["sizeBytes"].toInteger());
        if (!available.isEmpty() && !pkg["candidate"].toBool()) {
            row->setForeground(Available, QColor(K1::success));
            row->setIcon(Available, art("updates"));
        }
        for (int i = 0; i < row->columnCount(); ++i)
            row->setToolTip(i, Qt::convertFromPlainText(row->text(i)));
        if (source == "AppImage") {
            // Keep the build fingerprint in the tooltip and confirmation.
            for (auto column : {Version, Available})
                row->setText(column, row->text(column).section(" · ", 0, 0));
        }
        if (state.selected.contains(rowId(pkg))) {
            row->setSelected(true);
            if (rowId(pkg) == state.current)
                table->setCurrentItem(row, Name, QItemSelectionModel::NoUpdate);
        }
    };
    if (page == Discover) {
        QHash<QString, QJsonObject> installed;
        for (const auto &pkg : std::as_const(packages)) {
            const auto source = pkg["source"].toString();
            auto name = pkg["name"].toString();
            if (source == "Flatpak")
                name = name.section(':', 1).section('/', 0, 0);
            const auto id = key(source, name);
            if (!installed.contains(id) || pkg["request"].isString())
                installed.insert(id, pkg);
        }
        for (const auto &source : packageSources) {
            const auto items = discovery.results.value(source).toObject().value("items").toArray();
            for (const auto &item : items) {
                QJsonObject pkg = item.toObject();
                const auto id = key(source, pkg.value("name").toString());
                if (installed.contains(id)) {
                    addRow(installed[id]);
                    continue;
                }
                pkg.insert("source", source);
                pkg.insert("available", pkg.take("version"));
                pkg.insert("candidate", true);
                addRow(pkg);
            }
        }
    } else {
        for (const auto &pkg : std::as_const(page == Installed ? packages : updates))
            addRow(pkg);
    }
    table->setSortingEnabled(true);
    filter(state.selected.isEmpty());
    if (state.selected.contains(rowId(selected(table->currentItem()))))
        table->verticalScrollBar()->setValue(state.scroll);
}

void PackageBrowser::filter(bool matchName) {
    const auto text = term->text().simplified();
    const auto words = text.split(' ', Qt::SkipEmptyParts);
    const bool searching = page == Discover;
    const bool canSearch = channel != "AppImage" && lookup.state() == QProcess::NotRunning
                           && !text.isEmpty() && !text.startsWith('-');
    search->setEnabled(canSearch);
    addImage->setEnabled(!loading());

    const QSignalBlocker block(table);
    QHash<QString, int> sourceCounts;
    QHash<Reason, int> typeCounts;
    QList<QJsonObject> visible;
    QTreeWidgetItem *best = nullptr;
    int bestRank = 3;
    for (int i = 0; i < table->topLevelItemCount(); ++i) {
        auto *item = table->topLevelItem(i);
        const auto pkg = selected(item);
        const auto source = pkg["source"].toString();
        const auto name = item->text(Name);
        QString searchable;
        if (page == Updates && !words.isEmpty()) {
            const auto fields = pkg["updateDetails"].toObject();
            searchable = QStringList{source, pkg["current"].toString(), pkg["available"].toString(),
                                     fields["repository"].toString(), fields["description"].toString()}.join(' ');
        }
        const bool matches = searching || std::all_of(words.begin(), words.end(), [&](const QString &word) {
            return name.contains(word, Qt::CaseInsensitive) || item->text(Description).contains(word, Qt::CaseInsensitive)
                   || searchable.contains(word, Qt::CaseInsensitive);
        });
        const bool inSource = channel.isEmpty() || channel == source;
        const auto type = pkg["automatic"].toBool() ? Dependency : Explicit;
        const bool orphan = pkg["orphan"].toBool();
        const bool inType = page != Installed || reason == All || type == reason || (reason == Orphan && orphan);
        if (matches && inSource) {
            ++typeCounts[All];
            ++typeCounts[type];
            if (orphan)
                ++typeCounts[Orphan];
        }
        if (matches && inType) {
            ++sourceCounts[""];
            ++sourceCounts[source];
        }
        const bool show = matches && inSource && inType;
        if (!show && item->isSelected())
            item->setSelected(false);
        item->setHidden(!show);
        if (!show)
            continue;
        visible << pkg;
        int rank = 2;
        if (!text.isEmpty() && name.startsWith(text, Qt::CaseInsensitive))
            rank = name.size() == text.size() ? 0 : 1;
        if (rank < bestRank) {
            best = item;
            bestRank = rank;
        }
    }
    for (auto it = filters.begin(); it != filters.end(); ++it) {
        it.value()->setChecked(it.key() == channel);
        const bool unsearched = searching && (it.key() == "AppImage" || discovery.results.isEmpty() ||
            (discovery.source.isEmpty() ? it.key() == "uv" : it.key() != discovery.source));
        setCount(it.value(), unsearched ? -1 : sourceCounts.value(it.key()));
    }
    for (auto it = reasons.begin(); it != reasons.end(); ++it) {
        it.value()->setChecked(it.key() == reason);
        setCount(it.value(), typeCounts.value(it.key()));
    }
    filterMenu->setIcon(filters[channel]->icon());
    filterMenu->setChecked(!channel.isEmpty() || (page == Installed && reason != All));
    auto filterText = filters[channel]->text();
    if (page == Installed)
        filterText += " · " + reasons[reason]->text();
    filterMenu->setToolTip(filterText);
    filterMenu->setAccessibleDescription(filterText);
    table->setColumnHidden(Available, page == Installed && updates.isEmpty());
    const int width = sidebar->widget()->layout()->minimumSize().width();
    sidebar->setFixedWidth(qMax(K1::rail, width + sidebar->verticalScrollBar()->sizeHint().width()));
    if (best && (table->selectedItems().isEmpty() || (matchName && bestRank < 2))) {
        table->setCurrentItem(best, Name, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        table->scrollToItem(best);
    } else if (!table->currentItem() || table->currentItem()->isHidden()) {
        table->setCurrentItem(table->selectedItems().value(0), Name, QItemSelectionModel::NoUpdate);
    }
    showListStatus(visible);
    selectionChanged();
    emit statusChanged();
}

void PackageBrowser::showListStatus(const QList<QJsonObject> &visible) {
    const bool blank = visible.isEmpty();
    const bool entering = page == Discover && discovery.results.isEmpty();
    table->setVisible(!blank);
    empty->parentWidget()->setVisible(blank);
    findOnline->setVisible(blank && page == Installed && search->isEnabled() && !loading());
    if (loading())
        empty->setText(tr("Loading…"));
    else if (channel == "AppImage" && (page == Discover || (page == Installed && term->text().isEmpty()
             && reason == All && local["AppImage"].toObject()["error"].toString().isEmpty())))
        empty->setText(tr("Choose Install AppImage to add a local .AppImage file to the Start menu."));
    else if (entering)
        empty->setText(channel == "Plugins" ? tr("Enter the HTTPS Git URL of an Omarchy plugin.")
                     : channel == "uv" ? tr("Enter a PyPI tool name to install with uv.")
                     : tr("Enter a keyword and press Return to search."));
    else if (!errors.isEmpty())
        empty->setText(tr("No results. Check Errors for unavailable sources."));
    else if (page == Updates && term->text().trimmed().isEmpty())
        empty->setText(report.isEmpty() ? tr("Checking for updates…")
                     : channel.isEmpty() ? tr("Your system is up to date") : tr("No updates for %1.").arg(sourceTitle(channel)));
    else
        empty->setText(tr("No matching packages."));

    QStringList summary{visible.size() == 1 ? tr("1 package") : tr("%1 packages").arg(visible.size())};
    if (blank && entering && channel != "AppImage")
        summary = {tr("Choose a source to narrow your search.")};
    if (page == Discover && channel == "AppImage")
        summary = {tr("The original file is kept.")};
    if (!blank) {
        const auto size = reportedSize(visible);
        if (!size.isEmpty() && page == Installed)
            summary << size;
        if (page == Updates && std::any_of(visible.begin(), visible.end(), repositoryPackage))
            summary << tr("Pacman upgrades all repository packages together, including Omarchy.");
        else
            summary << tr("Use Ctrl or Shift to select multiple packages.");
    }
    listSummary = summary.join("   ·   ");
}

void PackageBrowser::selectionChanged() {
    selection.clear();
    const auto rows = table->selectedItems();
    for (auto *row : rows)
        selection << selected(row);

    QList<QJsonObject> path;
    if (selection.size() == 1) {
        path << selection.first();
        if (!history.isEmpty() && key(path.first()) == key(history.first())) {
            for (int i = 1; i < history.size(); ++i) {
                const auto pkg = packages.value(key(history[i]));
                if (pkg.isEmpty())
                    break;
                path << pkg;
            }
        }
    }
    history = path;
    showDetails();
}

void PackageBrowser::copyNames() {
    QStringList names;
    for (const auto &pkg : std::as_const(selection))
        names << pkg["name"].toString();
    if (!names.isEmpty())
        QApplication::clipboard()->setText(names.join('\n'));
}

QList<QJsonObject> PackageBrowser::targets(const QString &action) const {
    QList<QJsonObject> rows;
    const auto candidates = history.isEmpty() ? selection : QList<QJsonObject>{history.last()};
    for (const auto &pkg : candidates) {
        const bool removable = pkg["removable"].toBool();
        if (pkg["candidate"].toBool()) {
            if (action == "install")
                rows << pkg;
        } else if (action == "remove" && removable) {
            rows << pkg;
        } else if (action == "update" && pkg.contains("available")
                   && (pkg["updatable"].toBool(removable) || systemPackage(pkg))) {
            rows << pkg;
        }
    }
    return rows;
}

void PackageBrowser::showDetails() {
    details->setVisible(!selection.isEmpty());
    if (selection.isEmpty()) {
        toggleDetails->setChecked(false);
        fitPanes();
        return;
    }
    const bool multi = selection.size() > 1;
    const auto pkg = multi ? QJsonObject() : history.last();
    const auto source = pkg["source"].toString();
    const bool candidate = pkg["candidate"].toBool();
    const bool showUpdate = page == Updates && history.size() <= 1;
    back->setVisible(history.size() > 1);
    QStringList info;
    QString text;
    if (multi) {
        title->display(tr("%1 selected").arg(selection.size()));
        const auto size = reportedSize(selection);
        if (!size.isEmpty())
            info << size;
        if (!showUpdate) {
            QStringList names;
            for (const auto &item : std::as_const(selection))
                names << item["name"].toString();
            text = names.join(", ");
        }
    } else {
        QString name = pkg["name"].toString();
        if (history.size() > 1)
            name += "   " + pkg["version"].toString();
        title->display(name);
        if (!showUpdate)
            info << sourceTitle(source);
        if (pkg.contains("automatic"))
            info << (pkg["orphan"].toBool() ? tr("Orphan") : pkg["automatic"].toBool() ? tr("Dependency") : tr("Explicit"));
        if (!pkg["size"].toString().isEmpty())
            info << pkg["size"].toString();
        text = pkg["description"].toString();
        if (text.isEmpty() && candidate && source == "uv")
            text = tr("uv will resolve this exact name on PyPI during installation.");
        if (text.isEmpty() && !showUpdate && !candidate && !pkg.contains("depends"))
            text = tr("This source does not report dependencies.");
    }
    metadata->setText(info.join(" · "));
    updateDetails->setVisible(showUpdate);
    if (showUpdate) {
        QStringList lines;
        for (const auto &item : std::as_const(selection))
            lines << updateSummary(item, multi);
        updateDetails->setHtml(lines.join("<br>"));
    }
    description->display(text);
    description->setVisible(!showUpdate && !text.isEmpty());

    const bool ready = !loading() && !local.isEmpty() && !local.contains("error");
    auto action = [&](QPushButton *button, const QString &label, int count) {
        button->setVisible(count > 0);
        button->setEnabled(ready && (button != upgrade || canUpdate));
        button->setText(multi ? tr("%1 (%2)").arg(label).arg(count) : label);
    };
    const auto available = targets("update");
    const auto installs = targets("install");
    action(install, tr("Install"), installs.size());
    for (auto *button : {editImage, replaceImage}) {
        button->setVisible(source == "AppImage" && pkg["removable"].toBool());
        button->setEnabled(ready);
    }
    action(remove, tr("Uninstall"), installs.isEmpty() ? targets("remove").size() : 0);
    action(upgrade, tr("Update"), installs.isEmpty() ? available.size() : 0);
    if (std::all_of(available.begin(), available.end(), systemPackage)
        && std::any_of(available.begin(), available.end(), repositoryPackage))
        upgrade->setText(tr("Update system"));

    for (auto *tree : {dependencies, dependents}) {
        const auto field = tree->objectName();
        tree->clear();
        tree->setVisible(pkg.contains(field));
        if (!pkg.contains(field))
            continue;
        const auto count = pkg[field].toArray().size();
        tree->setColumnHidden(1, !count || source == "npm");
        tree->setHeaderLabel((tree == dependencies ? tr("Depends on (%1)") : tr("Required by (%1)")).arg(count));
        tree->setAccessibleName(tree->headerItem()->text(0));
        if (count)
            addDependencies(tree->invisibleRootItem(), field, pkg);
        else
            new QTreeWidgetItem(tree, {tr("None")});
        tree->scrollToTop();
    }
    fitPanes();
}

void PackageBrowser::addDependencies(QTreeWidgetItem *parent, const QString &field, const QJsonObject &pkg) {
    const auto source = pkg["source"].toString();
    const auto rows = pkg[field].toArray();
    for (const auto &entry : rows) {
        const auto name = entry.toString();
        const auto linked = packages.value(key(source, name));
        auto *item = new QTreeWidgetItem(parent);
        QString text = name;
        if (!linked.isEmpty()) {
            item->setData(0, Qt::UserRole, linked);
            item->setIcon(0, icons[linked["source"].toString()]);
            item->setText(1, linked["version"].toString());
            item->setForeground(1, QColor(K1::muted));
            item->setToolTip(1, Qt::convertFromPlainText(item->text(1)));
            // Expand one level at a time. Stop only cycles in this branch,
            // so shared dependencies remain visible under every parent.
            bool cycle = key(linked) == key(history.last());
            for (auto *node = parent; !cycle && node; node = node->parent())
                cycle = key(selected(node)) == key(linked);
            if (cycle)
                text += "  " + tr("(cycle)");
            else if (!linked[field].toArray().isEmpty())
                item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
        item->setText(0, text);
        item->setToolTip(0, Qt::convertFromPlainText(text));
    }
}

void PackageBrowser::chooseAppImage(bool replace) {
    if (loading() || (replace && history.isEmpty()))
        return;
    const auto current = replace ? history.last() : QJsonObject();
    const auto verb = replace ? tr("Update from file…") : tr("Install AppImage…");
    const auto path = QFileDialog::getOpenFileName(this, verb,
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
        tr("AppImage files (*.AppImage *.appimage *.APPIMAGE)"), nullptr, QFileDialog::DontResolveSymlinks);
    if (path.isEmpty())
        return;
    const QFileInfo file(path);
    const auto identity = Files::identity(path);
    if (!file.isFile() || file.isSymLink() || identity.isEmpty() || file.suffix().compare("AppImage", Qt::CaseInsensitive)) {
        QMessageBox::warning(this, verb, tr("Choose a regular .AppImage file."));
        return;
    }
    if (replace) {
        QMessageBox prompt(QMessageBox::Question, verb, {}, QMessageBox::Ok | QMessageBox::Cancel, this);
        prompt.setTextFormat(Qt::PlainText);
        prompt.setText(tr("Replace %1 with the selected AppImage?").arg(current["name"].toString()));
        prompt.setInformativeText(path);
        prompt.button(QMessageBox::Ok)->setText(tr("Update"));
        prompt.setDefaultButton(QMessageBox::Cancel);
        if (prompt.exec() != QMessageBox::Ok)
            return;
    } else if (!configureAppImage({}, path, identity)) {
        return;
    }
    if (loading() || Files::identity(path) != identity || (replace && (history.isEmpty() || history.last() != current))) {
        if (!replace)
            imageOptions.reset();
        QMessageBox::information(this, verb, tr("The package list changed. Review your selection and try again."));
        return;
    }
    QStringList args{"package", replace ? "replace" : "install", "AppImage"};
    if (replace)
        args << current["name"].toString() << current["version"].toString();
    args << path << QString::fromLatin1(identity);
    if (!replace) {
        args << "--options" << imageOptions->fileName();
        reason = All;
        tabs->setCurrentIndex(Installed);
        term->clear();
        selectSource("AppImage");
    }
    emit packageRequested(args, verb);
}

void PackageBrowser::editAppImage() {
    if (loading() || history.isEmpty())
        return;
    const auto current = history.last();
    if (current["source"] != "AppImage" || !current["removable"].toBool() || !configureAppImage(current))
        return;
    if (loading() || history.isEmpty() || rowId(history.last()) != rowId(current)
        || history.last()["version"] != current["version"] || history.last()["name"] != current["name"]) {
        imageOptions.reset();
        QMessageBox::information(this, tr("AppImage settings"),
                                 tr("The package list changed. Review your selection and try again."));
        return;
    }
    emit packageRequested({"package", "configure", "AppImage", current["name"].toString(),
                           current["version"].toString(), "--options", imageOptions->fileName()},
                          tr("AppImage settings"));
}

void PackageBrowser::manage(const QString &action) {
    const auto rows = targets(action);
    if (rows.isEmpty() || loading() || (action == "update" && !canUpdate))
        return;
    const auto verb = action == "install" ? tr("Install") : action == "remove" ? tr("Uninstall") : tr("Update");
    QStringList args;
    QSet<QString> chosen;
    bool repository = false;
    bool omarchy = false;
    for (const auto &pkg : rows) {
        chosen.insert(key(pkg));
        if (action == "update" && systemPackage(pkg)) {
            repository |= repositoryPackage(pkg);
            omarchy |= pkg["source"] == "Omarchy";
        } else {
            if (args.isEmpty())
                args << "package" << action;
            args << pkg["source"].toString() << pkg["name"].toString() << pkg["version"].toString();
            if (action == "update" && pkg["source"] == "AppImage")
                args << pkg["available"].toString();
        }
    }

    auto plan = rows;
    if (omarchy || repository) {
        args.prepend(!repository ? "dev-only" : omarchy ? "Omarchy" : "Pacman");
        if (repository) {
            for (const auto &pkg : std::as_const(updates)) {
                if (systemPackage(pkg) && !chosen.contains(key(pkg)) && (omarchy || pkg["name"] != "omarchy-dev-checkout"))
                    plan << pkg;
            }
        }
    }

    const auto heading = plan.size() == 1 ? tr("%1 %2").arg(verb, plan.first()["name"].toString())
                                          : tr("%1 %2 packages").arg(verb).arg(plan.size());
    const auto snapshot = updates;
    if (!confirm(plan, action, verb, heading, repository))
        return;
    if (loading() || rows != targets(action) || (action == "update" && (!canUpdate || updates != snapshot))) {
        QMessageBox::information(this, verb, tr("The package list changed. Review your selection and try again."));
        return;
    }
    emit packageRequested(args, heading);
}

bool PackageBrowser::confirm(const QList<QJsonObject> &plan, const QString &action, const QString &verb,
                             const QString &heading, bool repository) {
    QDialog dialog(this);
    dialog.setWindowTitle(verb);
    dialog.setMinimumWidth(460);
    auto *body = K1::dialogLayout(&dialog);
    auto *layout = K1::controlGroup(body);
    auto *prompt = new QLabel;
    prompt->setTextFormat(Qt::PlainText);
    prompt->setWordWrap(true);
    prompt->setText(tr("%1?").arg(heading));
    K1::headingLabel(prompt);
    layout->addWidget(prompt);

    if (repository) {
        auto *note = new QLabel(tr("Pacman upgrades all repository packages together, including Omarchy."));
        note->setWordWrap(true);
        layout->addWidget(note);
    }
    auto *list = new QTreeWidget;
    list->setAccessibleName(verb);
    list->setRootIsDecorated(false);
    list->setUniformRowHeights(true);
    list->setHeaderLabels({tr("Name"), tr("Source"), tr("Version")});
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(Name, QHeaderView::Stretch);
    list->header()->setSectionResizeMode(Source, QHeaderView::ResizeToContents);
    list->setColumnWidth(Version, 165);
    K1::rows(list, K1::navHeight);
    for (const auto &pkg : plan) {
        const auto source = pkg["source"].toString();
        auto version = action == "update" ? pkg["current"].toString() : pkg["version"].toString();
        if (action != "remove" && !pkg["available"].toString().isEmpty()) {
            if (!version.isEmpty())
                version += " → ";
            version += pkg["available"].toString();
        }
        auto *item = new QTreeWidgetItem(list, {pkg["name"].toString(), sourceTitle(source), version});
        item->setIcon(Name, icons[source]);
        item->setToolTip(Name, Qt::convertFromPlainText(item->text(Name)));
        item->setToolTip(Version, Qt::convertFromPlainText(version));
    }
    layout->addWidget(list);
    const auto impact = action == "remove" ? removalImpact(plan) : QString();
    const int visibleRows = qMin(list->topLevelItemCount(), impact.isEmpty() ? 10 : 6);
    list->setFixedHeight(list->header()->sizeHint().height() + 2 * list->frameWidth()
                         + list->sizeHintForRow(0) * visibleRows);
    if (action == "remove") {
        const auto size = reportedSize(plan);
        if (!size.isEmpty())
            layout->addWidget(new QLabel(size));
        if (!impact.isEmpty()) {
            auto *warning = new QLabel(tr("Other installed packages use this selection. The package manager may block removal."));
            warning->setWordWrap(true);
            layout->addWidget(warning);
            auto *affected = new QPlainTextEdit;
            affected->setAccessibleName(warning->text());
            affected->setReadOnly(true);
            affected->setPlainText(impact);
            affected->setStyleSheet(QString("background: %1; border: 1px solid %2; padding: 4px;").arg(K1::tooltip, K1::field));
            affected->setMaximumHeight(126);
            layout->addWidget(affected);
        }
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    body->addWidget(buttons);
    buttons->button(QDialogButtonBox::Ok)->setText(verb);
    auto *cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setText(tr("Cancel"));
    cancel->setDefault(true);
    cancel->setFocus();
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    return dialog.exec() == QDialog::Accepted;
}
