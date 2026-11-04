#include "runtime/dashboard/browser_panel.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QStyle>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <utility>

#include "runtime/dashboard/theme.hpp"

#if defined(CODEBEAT_HAS_WEBENGINE) && __has_include(<QWebEngineView>)
#include <QWebEngineView>
#include <QWebEnginePage>
#define CODEBEAT_BROWSER_AVAILABLE 1
#endif

using namespace codebeat::dashboard::theme;

namespace {

QToolButton* toolBtn(QWidget* parent, const QString& themeIcon, QStyle::StandardPixmap fallback) {
    auto* btn = new QToolButton(parent);
    btn->setIcon(themedIcon(themeIcon, fallback));
    btn->setFixedSize(28, 28);
    btn->setStyleSheet(
        "QToolButton { background-color: transparent; border: none; border-radius: 6px; }"
        "QToolButton:hover { background-color: #101a24; }"
        "QToolButton:disabled { opacity: 0.4; }");
    return btn;
}

// Turns whatever the user typed into a navigable URL: a real URL as-is, a
// bare domain gets https://, anything else is treated as a search query.
QUrl resolveNavigation(const QString& input) {
    const QString trimmed = input.trimmed();
    static const QRegularExpression domainLike(R"(^[\w.-]+\.[a-zA-Z]{2,}(/.*)?$)");
    if (trimmed.contains("://")) {
        return QUrl(trimmed);
    }
    if (domainLike.match(trimmed).hasMatch()) {
        return QUrl("https://" + trimmed);
    }
    QUrl url("https://duckduckgo.com/html/");
    QUrlQuery query;
    query.addQueryItem("q", trimmed);
    url.setQuery(query);
    return url;
}

}  // namespace

BrowserPanel::BrowserPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame());
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* toolbar = new QFrame(this);
    toolbar->setStyleSheet(QString("QFrame { background-color: %1; border-bottom: 1px solid %2; "
                                    "border-top-left-radius: 10px; border-top-right-radius: 10px; }")
                                .arg(kBgPanelAlt, kBorder));
    auto* toolbarLayout = new QHBoxLayout(toolbar);
    toolbarLayout->setContentsMargins(10, 6, 10, 6);
    toolbarLayout->setSpacing(6);

#ifdef CODEBEAT_BROWSER_AVAILABLE
    auto* view = new QWebEngineView(this);

    auto* backBtn = toolBtn(toolbar, "go-previous", QStyle::SP_ArrowBack);
    auto* fwdBtn = toolBtn(toolbar, "go-next", QStyle::SP_ArrowForward);
    auto* reloadBtn = toolBtn(toolbar, "view-refresh", QStyle::SP_BrowserReload);
    toolbarLayout->addWidget(backBtn);
    toolbarLayout->addWidget(fwdBtn);
    toolbarLayout->addWidget(reloadBtn);
    QObject::connect(backBtn, &QToolButton::clicked, view, &QWebEngineView::back);
    QObject::connect(fwdBtn, &QToolButton::clicked, view, &QWebEngineView::forward);
    QObject::connect(reloadBtn, &QToolButton::clicked, view, &QWebEngineView::reload);
#endif

    addressBar_ = new QLineEdit(toolbar);
    addressBar_->setPlaceholderText("Search or enter a URL...");
    addressBar_->setStyleSheet(
        QString("QLineEdit { background-color: %1; color: %2; border: 1px solid %3; border-radius: 7px; "
                "padding: 5px 10px; font-family: 'Segoe UI'; font-size: 12px; }"
                "QLineEdit:focus { border: 1px solid %4; }")
            .arg(kBgInset, kTextPrimary, kBorder, kAccentCyan));
    toolbarLayout->addWidget(addressBar_, 1);

    for (const auto& [label, url] : {std::pair{"GitHub", "https://github.com"},
                                      std::pair{"Docs", "https://doc.qt.io/qt-6/"},
                                      std::pair{"YouTube", "https://www.youtube.com"}}) {
        auto* quickBtn = new QToolButton(toolbar);
        quickBtn->setText(label);
        quickBtn->setStyleSheet(
            QString("QToolButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 6px; "
                    "padding: 3px 8px; font-family: 'Segoe UI'; font-size: 10px; }"
                    "QToolButton:hover { border: 1px solid %4; }")
                .arg(kBgInset, kTextSecondary, kBorder, kAccentCyan));
        const QString target = url;
        QObject::connect(quickBtn, &QToolButton::clicked, this, [this, target]() { navigateTo(target); });
        toolbarLayout->addWidget(quickBtn);
    }

    auto* summarizeBtn = new QToolButton(toolbar);
    summarizeBtn->setText("Summarize");
    summarizeBtn->setStyleSheet(
        QString("QToolButton { background-color: %1; color: #fff; border: none; border-radius: 6px; "
                "padding: 3px 10px; font-family: 'Segoe UI'; font-size: 10px; font-weight: 600; }"
                "QToolButton:hover { background-color: #19bde4; }")
            .arg(kAccentCyan));
    toolbarLayout->addWidget(summarizeBtn);
    layout->addWidget(toolbar);

#ifdef CODEBEAT_BROWSER_AVAILABLE
    layout->addWidget(view, 1);

    QObject::connect(addressBar_, &QLineEdit::returnPressed, this,
                      [this, view]() { view->load(resolveNavigation(addressBar_->text())); });
    QObject::connect(view, &QWebEngineView::urlChanged, this,
                      [this](const QUrl& url) { addressBar_->setText(url.toString()); });
    QObject::connect(summarizeBtn, &QToolButton::clicked, this, [this, view]() {
        const QString title = view->title();
        view->page()->toPlainText([this, title](const QString& text) { emit summarizeRequested(title, text); });
    });

    view->load(QUrl("https://duckduckgo.com/"));
#else
    auto* fallback = new QLabel(
        "Browser unavailable: install the Qt6 WebEngineWidgets development package and rebuild "
        "to enable this panel (e.g. `sudo apt-get install qt6-webengine-dev`).",
        this);
    fallback->setWordWrap(true);
    fallback->setAlignment(Qt::AlignCenter);
    fallback->setStyleSheet(mutedLabel());
    layout->addWidget(fallback, 1);
    summarizeBtn->setEnabled(false);
    addressBar_->setEnabled(false);
#endif
}

void BrowserPanel::navigateTo(const QString& urlOrQuery) {
#ifdef CODEBEAT_BROWSER_AVAILABLE
    if (auto* view = findChild<QWebEngineView*>()) {
        addressBar_->setText(urlOrQuery);
        view->load(resolveNavigation(urlOrQuery));
    }
#else
    Q_UNUSED(urlOrQuery);
#endif
}

void BrowserPanel::researchTopic(const QString& topic) {
#ifdef CODEBEAT_BROWSER_AVAILABLE
    auto* view = findChild<QWebEngineView*>();
    if (view == nullptr) {
        return;
    }
    addressBar_->setText(topic);

    // One-shot connection: only the load *this* call triggers should fire
    // the extraction, not every subsequent page the user navigates to.
    auto* connection = new QMetaObject::Connection();
    *connection = QObject::connect(view, &QWebEngineView::loadFinished, this, [this, view, topic, connection](bool ok) {
        QObject::disconnect(*connection);
        delete connection;
        if (!ok) {
            emit summarizeRequested(topic, QString());
            return;
        }
        view->page()->toPlainText([this, topic](const QString& text) {
            emit summarizeRequested(QString("Search results for \"%1\"").arg(topic), text);
        });
    });

    view->load(resolveNavigation(topic));
#else
    Q_UNUSED(topic);
#endif
}
