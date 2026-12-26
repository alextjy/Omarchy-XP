#include "syncthing.h"
#include "components.h"
#include "skin.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QPushButton>
#include <QSslConfiguration>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QXmlStreamReader>

#ifdef QT_WEBENGINEWIDGETS_LIB
#include <QFileDialog>
#include <QLibraryInfo>
#include <QWebEngineCertificateError>
#include <QWebEngineDownloadRequest>
#include <QWebEngineNewWindowRequest>
#include <QWebEngineProfile>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineView>
#include <unistd.h>
#endif

namespace {
QString configuration() {
    for (auto variable : {"STCONFDIR", "STHOMEDIR"})
        if (!qEnvironmentVariableIsEmpty(variable))
            return QDir(qEnvironmentVariable(variable)).filePath("config.xml");
    for (auto id : {QStandardPaths::GenericStateLocation, QStandardPaths::GenericConfigLocation}) {
        const auto file = QStandardPaths::writableLocation(id) + "/syncthing/config.xml";
        if (QFile::exists(file))
            return file;
    }
    return {};
}

struct Endpoint {
    QUrl url;
    QSslCertificate certificate = QSslCertificate();

    bool operator==(const Endpoint &) const = default;

    bool contains(const QUrl &other) const {
        const int port = url.scheme() == "https" ? 443 : 80;
        return other.scheme() == url.scheme() && other.host() == url.host()
            && other.port(port) == url.port(port) && other.userInfo().isEmpty();
    }
};

QUrl loopbackUrl(QString address, bool tls) {
    const auto overrideAddress = qEnvironmentVariable("STGUIADDRESS");
    if (!overrideAddress.isEmpty()) {
        address = overrideAddress;
        tls = address.startsWith("https://");
        if (tls || address.startsWith("http://"))
            address = address.sliced(address.indexOf("://") + 3);
    }
    if (address.startsWith(':'))
        address.prepend("127.0.0.1");
    QUrl url((tls ? "https://" : "http://") + address, QUrl::StrictMode);
    if (!url.isValid() || url.port() <= 0 || address.contains('@') || url.hasQuery() || url.hasFragment()
        || (!url.path().isEmpty() && url.path() != "/"))
        return {};
    if (url.host() == "localhost" || url.host() == "0.0.0.0")
        url.setHost("127.0.0.1");
    if (url.host() == "::")
        url.setHost("::1");
    if (!QHostAddress(url.host()).isLoopback())
        return {};
    url.setPath("/");
    return url;
}

// The GUI handles authentication, including login, logout and CSRF tokens.
// Only the listener address and its public TLS certificate are needed here.
Endpoint localGui(const QString &path) {
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    QXmlStreamReader xml(&file);
    if (!xml.readNextStartElement() || xml.name() != u"configuration")
        return {};
    Endpoint gui;
    while (xml.readNextStartElement()) {
        if (xml.name() != u"gui") {
            xml.skipCurrentElement();
            continue;
        }
        const auto enabled = xml.attributes().value("enabled");
        if (enabled == u"false" || enabled == u"0")
            return {};
        const bool tls = xml.attributes().value("tls") == u"true";
        while (xml.readNextStartElement()) {
            if (xml.name() == u"address")
                gui.url = loopbackUrl(xml.readElementText().trimmed(), tls);
            else
                xml.skipCurrentElement();
        }
    }
    if (xml.hasError())
        return {};
    if (gui.url.scheme() == "https") {
        QFile pem(QFileInfo(file).dir().filePath("https-cert.pem"));
        if (pem.open(QIODevice::ReadOnly))
            gui.certificate = QSslCertificate(&pem);
    }
    return gui;
}

#ifdef QT_WEBENGINEWIDGETS_LIB
bool canEmbed() {
    const auto helper = qEnvironmentVariable("QTWEBENGINEPROCESS_PATH",
        QLibraryInfo::path(QLibraryInfo::LibraryExecutablesPath) + "/QtWebEngineProcess");
    return geteuid() != 0 && QFileInfo(helper).isExecutable();
}

class LocalRequests final : public QWebEngineUrlRequestInterceptor {
public:
    LocalRequests(QObject *parent, const Endpoint &gui) : QWebEngineUrlRequestInterceptor(parent), gui(gui) {}

    void interceptRequest(QWebEngineUrlRequestInfo &request) override {
        if (!gui.contains(request.requestUrl()))
            request.block(true);
    }

private:
    const Endpoint gui;
};

// Fill only a freshly opened Add Folder form. Keep Angular's validation,
// defaults, sharing and save/cancel handlers in charge of the operation.
QWebEngineScript folderSuggestion(const QString &folder) {
    const QJsonArray fields{QFileInfo(folder).fileName(), folder};
    const auto values = QString::fromUtf8(QJsonDocument(fields).toJson(QJsonDocument::Compact));
    QWebEngineScript script;
    script.setWorldId(QWebEngineScript::ApplicationWorld);
    script.setInjectionPoint(QWebEngineScript::DocumentReady);
    script.setSourceCode(QStringLiteral(R"JS(
        document.addEventListener('click', event => {
            if (!event.isTrusted || !event.target.closest('button[ng-click="addFolder()"]')) return;
            const modal = document.querySelector('#editFolder');
            if (!modal) return;
            const observer = new MutationObserver(() => {
                if (!modal.classList.contains('in')) return;
                observer.disconnect();
                const path = modal.querySelector('#folderPath');
                const label = modal.querySelector('#folderLabel');
                const id = modal.querySelector('#folderID');
                if (!path || path.readOnly || !label || !id || id.readOnly || !id.value) return;
                const [name, directory] = %1;
                if (!label.value) {
                    label.value = name;
                    label.dispatchEvent(new Event('input', {bubbles: true}));
                }
                path.value = directory;
                path.dispatchEvent(new Event('input', {bubbles: true}));
            });
            observer.observe(modal, {attributes: true, attributeFilter: ['class']});
            setTimeout(() => observer.disconnect(), 5000);
        }, true);
    )JS").arg(values));
    return script;
}

class GuiPage final : public QWebEnginePage {
public:
    GuiPage(QWebEngineProfile *profile, const Endpoint &endpoint, const QString &folder, QWidget *view)
        : QWebEnginePage(profile, view), gui(endpoint) {
        profile->setUrlRequestInterceptor(new LocalRequests(profile, gui));
        profile->setHttpAcceptLanguage(QLocale().name().replace('_', '-') + ",en;q=0.8");
        settings()->setAttribute(QWebEngineSettings::NavigateOnDropEnabled, false);
        settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);
        settings()->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
        settings()->setUnknownUrlSchemePolicy(QWebEngineSettings::AllowUnknownUrlSchemesFromUserInteraction);
        if (QFileInfo(folder).isDir() && QDir::isAbsolutePath(folder))
            scripts().insert(folderSuggestion(folder));

        connect(this, &QWebEnginePage::certificateError, this, [this](QWebEngineCertificateError error) {
            if (error.isOverridable() && gui.contains(error.url()) && !gui.certificate.isNull()
                && error.certificateChain().value(0) == gui.certificate)
                error.acceptCertificate();
            else
                error.rejectCertificate();
        });
        connect(this, &QWebEnginePage::newWindowRequested, this, [this](QWebEngineNewWindowRequest &request) {
            if (!request.isUserInitiated())
                return;
            const auto url = request.requestedUrl();
            if (gui.contains(url) && url.path() == "/rest/debug/support")
                download(url);
            else if (url.scheme() == "https" && url.userInfo().isEmpty()
                     && (url.host() == "syncthing.net" || url.host().endsWith(".syncthing.net")
                         || (url.host() == "github.com" && url.path().startsWith("/syncthing/"))))
                QDesktopServices::openUrl(url);
        });
        connect(profile, &QWebEngineProfile::downloadRequested, this, [this, view](QWebEngineDownloadRequest *request) {
            if (!gui.contains(request->url()) || request->url().path() != "/rest/debug/support")
                return;
            const auto name = QFileInfo(request->suggestedFileName()).fileName();
            const auto path = QFileDialog::getSaveFileName(view, tr("Save Syncthing support bundle"), name);
            if (path.isEmpty())
                return;
            request->setDownloadDirectory(QFileInfo(path).absolutePath());
            request->setDownloadFileName(QFileInfo(path).fileName());
            request->accept();
        });
        connect(this, &QWebEnginePage::recommendedStateChanged, this, [this](LifecycleState state) {
            if (!isVisible() && state != LifecycleState::Active)
                setLifecycleState(LifecycleState::Frozen);
        });
    }

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType, bool mainFrame) override {
        // Syncthing's Share ID dialog opens a draft without a recipient.
        const bool draft = mainFrame && (url.scheme() == "mailto" || url.scheme() == "sms")
            && url.authority().isEmpty() && url.path().isEmpty();
        return gui.contains(url) || draft;
    }

    // The official GUI may log request bodies, credentials and device IDs.
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel, const QString &, int, const QString &) override {}

private:
    const Endpoint gui;
};
#endif

class Manager final : public QDialog {
public:
    Manager(QWidget *parent, const QString &folder) : QDialog(parent), folder(folder) {
        setObjectName("syncthing");
        setWindowTitle(tr("Syncthing Manager"));
        setWindowIcon(art("shared"));
        resizeForScreen(this, {1180, 760});
        network.setProxy(QNetworkProxy::NoProxy);

        auto *layout = K1::dialogLayout(this);
        auto *head = new QHBoxLayout;
        head->setSpacing(K1::gap);
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        head->addWidget(status, 1);
        head->addWidget(start);
        layout->addLayout(head);
        layout->addLayout(body, 1);
        auto *row = new QHBoxLayout;
        row->setSpacing(K1::gap);
        auto *path = new QLineEdit(folder);
        path->setReadOnly(true);
        path->setFont(K1::monoFont());
        path->setAccessibleName(tr("Folder path"));
        path->setToolTip(folder);
        row->addWidget(path, 1);
        auto *copy = new QPushButton(tr("Copy path"));
        connect(copy, &QPushButton::clicked, this, [folder] { QApplication::clipboard()->setText(folder); });
        for (auto *button : {copy, browser, refresh}) {
            button->setAutoDefault(false);
            row->addWidget(button);
        }
        start->setAutoDefault(false);
        layout->addLayout(row);
        connect(browser, &QPushButton::clicked, this, [this] {
            if (!QDesktopServices::openUrl(active.url))
                message(tr("Could not open the browser."));
        });
        connect(refresh, &QPushButton::clicked, this, [this] { check(true); });
        monitor.setSingleShot(true);
        connect(&monitor, &QTimer::timeout, this, [this] { check(); });

        serviceTimeout.setSingleShot(true);
        connect(&serviceTimeout, &QTimer::timeout, this, [this] {
            state = ServiceState::StartTimedOut;
            service.kill();
        });
        connect(start, &QPushButton::clicked, this, [this] {
            monitor.stop();
            state = ServiceState::Starting;
            controls();
            message(tr("Starting Syncthing…"));
            serviceTimeout.start(15000);
            service.start("systemctl", {"--user", "start", "syncthing.service"});
        });
        connect(&service, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                startFinished(false);
        });
        connect(&service, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            startFinished(code == 0 && status == QProcess::NormalExit);
        });
        controls();
        message(tr("Connecting to Syncthing…"));
    }

    ~Manager() override {
        service.disconnect(this);
        if (service.state() != QProcess::NotRunning) {
            service.kill();
            service.waitForFinished(1000);
        }
    }

protected:
    void showEvent(QShowEvent *event) override {
        QDialog::showEvent(event);
        check();
    }
    void hideEvent(QHideEvent *event) override {
        monitor.stop();
        if (auto *previous = std::exchange(probe, nullptr)) {
            previous->abort();
            controls();
        }
        QDialog::hideEvent(event);
    }

private:
    // A periodic probe may run while the verified GUI is still usable.
    enum class ServiceState { Offline, Starting, StartTimedOut, Online };

    void message(const QString &text, bool canStart = false) {
        status->setText(text);
        status->setVisible(!text.isEmpty());
        start->setVisible(canStart);
    }

    bool busy() const {
        return probe || state == ServiceState::Starting || state == ServiceState::StartTimedOut;
    }

    void controls() {
        start->setEnabled(!busy());
        refresh->setEnabled(!busy());
        browser->setEnabled(state == ServiceState::Online);
    }

    void startFinished(bool success) {
        serviceTimeout.stop();
        const bool expired = state == ServiceState::StartTimedOut;
        state = ServiceState::Offline;
        controls();
        if (success && !expired) {
            check(true);
            return;
        }
        message(expired ? tr("Starting Syncthing timed out.")
                        : tr("Could not start the Syncthing user service."), true);
        later(10000);
    }

    void later(int delay) {
        if (isVisible() && !isMinimized())
            monitor.start(delay);
    }

    void check(bool reload = false) {
        if (busy() || !isVisible() || isMinimized())
            return;
        monitor.stop();
        const auto path = configuration();
        const auto gui = localGui(path);
        if (gui != active)
            clearGui();
        if (gui.url.isEmpty()) {
            const bool missing = path.isEmpty() || !QFileInfo::exists(path);
            message(missing ? tr("Start the user service to create a local Syncthing configuration.")
                            : tr("Enable the Syncthing GUI on a local loopback address in config.xml."), missing);
            later(5000);
            return;
        }

        if (reload)
            message(tr("Connecting to Syncthing…"));
        QNetworkRequest request(gui.url.resolved(QUrl("/rest/noauth/health")));
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setTransferTimeout(std::chrono::seconds(4));
        auto *reply = network.get(request);
        probe = reply;
        controls();
        connect(reply, &QNetworkReply::sslErrors, this, [reply, gui](const QList<QSslError> &errors) {
            if (!gui.certificate.isNull() && reply->sslConfiguration().peerCertificate() == gui.certificate)
                reply->ignoreSslErrors(errors);
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, gui, reload] {
            reply->deleteLater();
            if (probe != reply)
                return;
            probe = nullptr;
            controls();
            if (!isVisible() || isMinimized())
                return;
            // The service can change its listener or certificate during the probe.
            if (gui != localGui(configuration())) {
                check(true);
                return;
            }
            const bool healthy = !reply->error() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute) == 200
                && reply->hasRawHeader("X-Syncthing-Version")
                && QJsonDocument::fromJson(reply->read(1024)).object()["status"] == "OK";
            const bool reconnect = state != ServiceState::Online;
            state = healthy ? ServiceState::Online : ServiceState::Offline;
            controls();
            if (!healthy) {
                const bool offline = reply->error() == QNetworkReply::ConnectionRefusedError;
                message(offline ? tr("The local Syncthing service is offline.")
                                : tr("Could not verify the local Syncthing GUI."), offline);
                later(3000);
                return;
            }
            active = gui;
            if (reload || reconnect)
                openGui();
            later(10000);
        });
    }

    void clearGui() {
        state = ServiceState::Offline;
        controls();
#ifdef QT_WEBENGINEWIDGETS_LIB
        view.reset();
        profile.reset();
#endif
        active = {};
    }

    void openGui() {
#ifdef QT_WEBENGINEWIDGETS_LIB
        if (canEmbed()) {
            if (!view) {
                profile = std::make_unique<QWebEngineProfile>();
                view = std::make_unique<QWebEngineView>(this);
                view->setAccessibleName(tr("Syncthing Manager"));
                view->setPage(new GuiPage(profile.get(), active, folder, view.get()));
                body->addWidget(view.get());
                connect(view.get(), &QWebEngineView::loadFinished, this, [this](bool ok) {
                    message(ok ? QString() : tr("Could not load Syncthing. Refresh or open it in your browser."));
                });
                connect(view.get(), &QWebEngineView::renderProcessTerminated, this, [this] {
                    message(tr("Could not load Syncthing. Refresh or open it in your browser."));
                });
            }
            message(tr("Connecting to Syncthing…"));
            view->load(active.url);
            view->show();
            return;
        }
#endif
        message(tr("The embedded view is unavailable. Open Syncthing in your browser."));
    }

    const QString folder;
    ServiceState state = ServiceState::Offline;
    Endpoint active;
    QNetworkAccessManager network;
    QNetworkReply *probe = nullptr;
    QTimer monitor;
    QProcess service;
    QTimer serviceTimeout;
    QVBoxLayout *body = new QVBoxLayout;
    QLabel *status = new QLabel;
    QPushButton *start = new QPushButton(tr("Start Syncthing"));
    QPushButton *browser = new QPushButton(tr("Open in browser"));
    QPushButton *refresh = new QPushButton(tr("&Refresh"));
#ifdef QT_WEBENGINEWIDGETS_LIB
    std::unique_ptr<QWebEngineProfile> profile;
    std::unique_ptr<QWebEngineView> view;
#endif
};
}

void showSyncthing(QWidget *parent, const QString &folder) {
    if (!requireComponent(parent, Component::Syncthing))
        return;
    auto *dialog = new Manager(parent, folder);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}
