#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEasingCurve>
#include <QElapsedTimer>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "icons.h"
#include "sysinfo.h"
#include "yt_engine.h"

static QIcon svgIcon(const char *svg) {
    QPixmap pm;
    pm.loadFromData(QByteArray(svg), "SVG");
    return QIcon(pm);
}

static QPixmap svgPixmap(const char *svg, int sz = 15) {
    QPixmap pm;
    pm.loadFromData(QByteArray(svg), "SVG");
    return pm.isNull() ? pm : pm.scaled(sz, sz, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

static const char *QT_QSS = R"(
* { font-family: "Inter", "Noto Sans", sans-serif; color: #EEF2FF; }
QWidget#Root { background: transparent; }
QFrame#IslandPill {
    background-color: #0B0C10;
    border: 1px solid rgba(255, 255, 255, 0.15);
    border-radius: 22px;
}
QFrame#IslandPill[expanded="true"] {
    border-bottom-left-radius: 0px;
    border-bottom-right-radius: 0px;
    border-bottom: 1px solid rgba(255, 255, 255, 0.08);
}
QLabel#Brand { font-size: 13px; font-weight: 700; color: #FFFFFF; }
QLabel#Telemetry { font-size: 11px; font-weight: 600; color: #9CA3AF; }
QLabel#Chevron { font-size: 12px; font-weight: 700; color: #60A5FA; }
QPushButton#RedCloseDot {
    background-color: #FF3B30;
    border: 1px solid #FF6961;
    border-radius: 9px;
    min-width: 18px; max-width: 18px;
    min-height: 18px; max-height: 18px;
    color: transparent; font-size: 11px; font-weight: 800; padding: 0px;
}
QPushButton#RedCloseDot:hover { background-color: #FF2D20; color: #3A0705; }
QFrame#MainPanel {
    background-color: #11131B;
    border: 1px solid rgba(255, 255, 255, 0.12);
    border-top: none;
    border-bottom-left-radius: 20px;
    border-bottom-right-radius: 20px;
}
QFrame#Sidebar {
    background-color: #0D0F16;
    border-right: 1px solid rgba(255, 255, 255, 0.07);
    border-bottom-left-radius: 20px;
}
QPushButton#NavBtn {
    background: transparent; border: none; border-radius: 10px;
    padding: 9px 12px; text-align: left; font-size: 13px; font-weight: 600; color: #9CA3AF;
}
QPushButton#NavBtn:hover { background: rgba(255, 255, 255, 0.06); color: #F3F4F6; }
QPushButton#NavBtn[active="true"] { background: rgba(59, 130, 246, 0.20); color: #60A5FA; }
QFrame#Card { background-color: #181B26; border: 1px solid rgba(255, 255, 255, 0.08); border-radius: 14px; }
QLabel#PageTitle { font-size: 20px; font-weight: 700; color: #FFFFFF; }
QLabel#PageSub { font-size: 12px; color: #9CA3AF; }
QLabel#CardTitle { font-size: 12px; font-weight: 600; color: #9CA3AF; }
QLabel#CardValue { font-size: 22px; font-weight: 700; color: #FFFFFF; }
QLabel#CardSub { font-size: 11px; color: #8B93A7; }
QProgressBar { background-color: #252A3A; border: none; border-radius: 4px; height: 7px; }
QProgressBar::chunk { background-color: #3B82F6; border-radius: 4px; }
QLineEdit { background: #181B26; border: 1px solid rgba(255,255,255,0.12); border-radius: 9px; padding: 7px 10px; }
QPushButton#PrimaryBtn { background: #2563EB; border: none; border-radius: 8px; padding: 7px 14px; font-weight: 600; }
QPushButton#SecondaryBtn { background: #232736; border: 1px solid rgba(255,255,255,0.1); border-radius: 8px; padding: 7px 12px; font-weight: 600; }
QPushButton#DangerBtn { background: rgba(239,68,68,0.18); border: 1px solid rgba(239,68,68,0.4); border-radius: 8px; padding: 7px 12px; color: #FCA5A5; font-weight: 600; }
QTableWidget { background: #151822; border: 1px solid rgba(255,255,255,0.08); border-radius: 10px; }
QHeaderView::section { background: #1B1F2C; color: #9CA3AF; border: none; padding: 6px; }
QScrollArea { background: transparent; border: none; }
QLabel#Toast { background: #1E293B; border: 1px solid rgba(96,165,250,0.4); border-radius: 8px; padding: 6px 12px; color: #BFDBFE; }
)";

class IslandBar : public QFrame {
public:
    QLabel *telemetry;
    QLabel *chevron;
    QPushButton *closeDot;
    std::function<void()> onToggle;

    IslandBar(std::function<void()> toggleCb, std::function<void()> closeCb)
        : onToggle(std::move(toggleCb)) {
        setObjectName("IslandPill");
        setFixedHeight(44);
        setCursor(Qt::PointingHandCursor);

        auto *lay = new QHBoxLayout(this);
        lay->setContentsMargins(16, 0, 14, 0);
        lay->setSpacing(10);

        auto *logo = new QLabel();
        logo->setPixmap(svgPixmap(SVG_LOGO, 15));
        auto *brand = new QLabel("LinToys");
        brand->setObjectName("Brand");
        telemetry = new QLabel("CPU 0% · RAM 0%");
        telemetry->setObjectName("Telemetry");
        chevron = new QLabel();
        chevron->setPixmap(svgPixmap(SVG_CHEVRON_DOWN, 14));

        closeDot = new QPushButton();
        closeDot->setIcon(svgIcon(SVG_CLOSE));
        closeDot->setIconSize(QSize(9, 9));
        closeDot->setObjectName("RedCloseDot");
        closeDot->setToolTip("Close");
        closeDot->setCursor(Qt::PointingHandCursor);
        connect(closeDot, &QPushButton::clicked, this, [cb = std::move(closeCb)]() { cb(); });

        lay->addWidget(logo);
        lay->addWidget(brand);
        lay->addWidget(telemetry);
        lay->addStretch();
        lay->addWidget(chevron);
        lay->addWidget(closeDot);
    }

    void setExpanded(bool exp) {
        setProperty("expanded", exp ? "true" : "false");
        chevron->setPixmap(svgPixmap(exp ? SVG_CHEVRON_UP : SVG_CHEVRON_DOWN, 14));
        style()->unpolish(this);
        style()->polish(this);
    }

protected:
    void mousePressEvent(QMouseEvent *ev) override {
        if (ev->button() == Qt::LeftButton && !closeDot->geometry().contains(ev->position().toPoint())) {
            onToggle();
        }
        QFrame::mousePressEvent(ev);
    }
};

class LinToysQtWindow : public QWidget {
    static constexpr int COLLAPSED_W = 330;
    static constexpr int COLLAPSED_H = 44;
    static constexpr int EXPANDED_W = 960;
    static constexpr int EXPANDED_H = 650;

    bool expanded_ = false;
    IslandBar *island_;
    QFrame *panel_;
    QStackedWidget *stack_;
    QLabel *toast_;
    QTimer *toastTimer_;
    QPropertyAnimation *anim_;
    QPushButton *navBtns_[9];

    QLabel *scoreLbl_;
    QLabel *cpuVal_, *cpuSub_, *ramVal_, *ramSub_, *diskVal_, *diskSub_, *netVal_, *netSub_;
    QProgressBar *cpuBar_, *ramBar_, *diskBar_, *netBar_;
    QLabel *specLbl_[7];

    QTableWidget *appsTable_;
    QLineEdit *appsSearch_;
    AppEntry apps_[512];
    int appsCount_ = 0;

    QTableWidget *svcTable_;
    QLineEdit *svcSearch_;
    QCheckBox *svcOptOnly_;
    ServiceEntry services_[512];
    int svcCount_ = 0;

    QLabel *trashLbl_, *thumbLbl_, *failedLbl_;
    char trashDir_[512], thumbDir_[512];

public:
    LinToysQtWindow() {
        setObjectName("Root");
        setWindowTitle("LinToys Qt");
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setStyleSheet(QT_QSS);

        const char *home = std::getenv("HOME");
        std::snprintf(trashDir_, sizeof(trashDir_), "%s/.local/share/Trash/files", home ? home : "");
        std::snprintf(thumbDir_, sizeof(thumbDir_), "%s/.cache/thumbnails", home ? home : "");

        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        island_ = new IslandBar([this]() { toggleMenu(); }, [this]() {
            char dummy[64]; sysinfo_youtube_stop(dummy, sizeof(dummy));
            qApp->quit();
        });
        outer->addWidget(island_);

        panel_ = new QFrame();
        panel_->setObjectName("MainPanel");
        panel_->setVisible(false);
        auto *pLay = new QHBoxLayout(panel_);
        pLay->setContentsMargins(0, 0, 0, 0);
        pLay->setSpacing(0);

        auto *side = new QFrame();
        side->setObjectName("Sidebar");
        side->setFixedWidth(180);
        auto *sLay = new QVBoxLayout(side);
        sLay->setContentsMargins(10, 14, 10, 14);
        sLay->setSpacing(6);

        const char *navNames[9] = {"Home", "Apps", "Services", "Boost", "Health", "Tweaks", "Editor", "Media", "Games"};
        const char *navSvgs[9] = {SVG_HOME, SVG_APPS, SVG_SERVICES, SVG_BOOST, SVG_HEALTH, SVG_TWEAKS, SVG_EDITOR, SVG_MEDIA, SVG_GAMES};
        for (int i = 0; i < 9; i++) {
            navBtns_[i] = new QPushButton(svgIcon(navSvgs[i]), navNames[i]);
            navBtns_[i]->setIconSize(QSize(15, 15));
            navBtns_[i]->setObjectName("NavBtn");
            navBtns_[i]->setCursor(Qt::PointingHandCursor);
            connect(navBtns_[i], &QPushButton::clicked, this, [this, i]() { selectTab(i); });
            sLay->addWidget(navBtns_[i]);
        }
        sLay->addStretch();
        pLay->addWidget(side);

        auto *right = new QVBoxLayout();
        right->setContentsMargins(0, 0, 0, 10);
        stack_ = new QStackedWidget();
        stack_->addWidget(buildHome());
        stack_->addWidget(buildApps());
        stack_->addWidget(buildServices());
        stack_->addWidget(buildBoost());
        stack_->addWidget(buildHealth());
        stack_->addWidget(buildTweaks());
        stack_->addWidget(buildEditor());
        stack_->addWidget(buildMedia());
        stack_->addWidget(buildGames());
        right->addWidget(stack_, 1);

        toast_ = new QLabel();
        toast_->setObjectName("Toast");
        toast_->setVisible(false);
        auto *tRow = new QHBoxLayout();
        tRow->setContentsMargins(18, 0, 18, 0);
        tRow->addWidget(toast_);
        tRow->addStretch();
        right->addLayout(tRow);
        pLay->addLayout(right, 1);

        outer->addWidget(panel_, 1);

        anim_ = new QPropertyAnimation(this, "geometry");
        anim_->setDuration(220);
        anim_->setEasingCurve(QEasingCurve::OutCubic);

        toastTimer_ = new QTimer(this);
        toastTimer_->setSingleShot(true);
        connect(toastTimer_, &QTimer::timeout, this, [this]() { toast_->setVisible(false); });

        auto *statsTimer = new QTimer(this);
        connect(statsTimer, &QTimer::timeout, this, [this]() { refreshStats(); });
        statsTimer->start(1500);

        selectTab(0);
        refreshStats();
        setGeometry(topCenterRect(COLLAPSED_W, COLLAPSED_H));
    }

    void toggleMenu() {
        expanded_ = !expanded_;
        island_->setExpanded(expanded_);
        QRect start = geometry();
        QRect end;
        if (expanded_) {
            panel_->setVisible(true);
            end = topCenterRect(EXPANDED_W, EXPANDED_H);
        } else {
            panel_->setVisible(false);
            end = topCenterRect(COLLAPSED_W, COLLAPSED_H);
        }
        anim_->stop();
        anim_->setStartValue(start);
        anim_->setEndValue(end);
        anim_->start();
    }

private:
    QRect topCenterRect(int w, int h) {
        QScreen *scr = QGuiApplication::primaryScreen();
        QRect geo = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
        return QRect(geo.x() + (geo.width() - w) / 2, geo.y() + 10, w, h);
    }

    void notify(const char *msg) {
        toast_->setText(QString::fromUtf8(msg));
        toast_->setVisible(true);
        toastTimer_->start(4000);
    }

    void selectTab(int idx) {
        stack_->setCurrentIndex(idx);
        for (int i = 0; i < 9; i++) {
            navBtns_[i]->setProperty("active", i == idx ? "true" : "false");
            navBtns_[i]->style()->unpolish(navBtns_[i]);
            navBtns_[i]->style()->polish(navBtns_[i]);
        }
    }

    QWidget *makeHeader(const char *t, const char *s = nullptr) {
        (void)s;
        auto *tl = new QLabel(t); tl->setObjectName("PageTitle");
        return tl;
    }

    QFrame *makeMetric(const char *title, QLabel **val, QLabel **sub, QProgressBar **bar) {
        auto *c = new QFrame(); c->setObjectName("Card");
        auto *l = new QVBoxLayout(c);
        auto *t = new QLabel(title); t->setObjectName("CardTitle");
        *val = new QLabel("0%"); (*val)->setObjectName("CardValue");
        *bar = new QProgressBar(); (*bar)->setRange(0, 100); (*bar)->setTextVisible(false);
        *sub = new QLabel("—"); (*sub)->setObjectName("CardSub");
        l->addWidget(t); l->addWidget(*val); l->addWidget(*bar); l->addWidget(*sub);
        return c;
    }

    QWidget *buildHome() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->setSpacing(10);

        auto *top = new QHBoxLayout();
        top->addWidget(makeHeader("Home", "Wintoys-style Linux dashboard, score & live telemetry"), 1);
        scoreLbl_ = new QLabel("Health Score: 100/100");
        scoreLbl_->setObjectName("CardTitle");
        top->addWidget(scoreLbl_);
        lay->addLayout(top);

        auto *grid = new QGridLayout();
        grid->setSpacing(10);
        grid->addWidget(makeMetric("CPU Usage", &cpuVal_, &cpuSub_, &cpuBar_), 0, 0);
        grid->addWidget(makeMetric("Memory", &ramVal_, &ramSub_, &ramBar_), 0, 1);
        grid->addWidget(makeMetric("Root Storage", &diskVal_, &diskSub_, &diskBar_), 1, 0);
        grid->addWidget(makeMetric("Network I/O", &netVal_, &netSub_, &netBar_), 1, 1);
        lay->addLayout(grid);

        auto *spec = new QFrame(); spec->setObjectName("Card");
        auto *sg = new QGridLayout(spec);
        const char *keys[7] = {"OS", "Kernel", "Desktop", "CPU", "GPU", "Host / IP", "Uptime"};
        for (int i = 0; i < 7; i++) {
            auto *k = new QLabel(keys[i]); k->setObjectName("CardTitle");
            specLbl_[i] = new QLabel("—");
            sg->addWidget(k, i / 2, (i % 2) * 2);
            sg->addWidget(specLbl_[i], i / 2, (i % 2) * 2 + 1);
        }
        lay->addWidget(spec);

        auto *act = new QHBoxLayout();
        auto *dns = new QPushButton("Flush DNS"); dns->setObjectName("SecondaryBtn");
        connect(dns, &QPushButton::clicked, this, [this]() { char m[128]; sysinfo_flush_dns(m, sizeof(m)); notify(m); });
        auto *ram = new QPushButton("Drop RAM Caches"); ram->setObjectName("SecondaryBtn");
        connect(ram, &QPushButton::clicked, this, [this]() { char m[128]; sysinfo_drop_ram_caches(m, sizeof(m)); notify(m); });
        auto *upd = new QPushButton("Check Updates"); upd->setObjectName("PrimaryBtn");
        connect(upd, &QPushButton::clicked, this, [this]() { char m[128]; sysinfo_check_updates(m, sizeof(m)); notify(m); });
        act->addWidget(dns); act->addWidget(ram); act->addWidget(upd); act->addStretch();
        lay->addLayout(act);
        lay->addStretch();
        return p;
    }

    void renderApps() {
        QString q = appsSearch_->text().trimmed().toLower();
        appsTable_->setRowCount(0);
        for (int i = 0; i < appsCount_; i++) {
            QString name = QString::fromUtf8(apps_[i].name);
            QString comment = QString::fromUtf8(apps_[i].comment);
            QString src = QString::fromUtf8(apps_[i].source);
            if (!q.isEmpty() && !name.toLower().contains(q) && !comment.toLower().contains(q) && !src.toLower().contains(q)) continue;
            int r = appsTable_->rowCount();
            appsTable_->insertRow(r);
            auto *it = new QTableWidgetItem(name);
            it->setData(Qt::UserRole, i);
            appsTable_->setItem(r, 0, it);
            appsTable_->setItem(r, 1, new QTableWidgetItem(src));
            appsTable_->setItem(r, 2, new QTableWidgetItem(comment));
        }
    }

    QWidget *buildApps() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Apps", "Search, launch, and uninstall Linux applications"));
        auto *bar = new QHBoxLayout();
        appsSearch_ = new QLineEdit();
        appsSearch_->setPlaceholderText("Search installed apps...");
        connect(appsSearch_, &QLineEdit::textChanged, this, [this]() { renderApps(); });
        auto *run = new QPushButton("Launch"); run->setObjectName("PrimaryBtn");
        connect(run, &QPushButton::clicked, this, [this]() {
            int r = appsTable_->currentRow();
            if (r < 0) { notify("Select an app first."); return; }
            int idx = appsTable_->item(r, 0)->data(Qt::UserRole).toInt();
            char msg[128]; sysinfo_launch_app(apps_[idx].exec_cmd, msg, sizeof(msg)); notify(msg);
        });
        auto *rem = new QPushButton("Uninstall"); rem->setObjectName("DangerBtn");
        connect(rem, &QPushButton::clicked, this, [this]() {
            int r = appsTable_->currentRow();
            if (r < 0) { notify("Select an app first."); return; }
            int idx = appsTable_->item(r, 0)->data(Qt::UserRole).toInt();
            char msg[160];
            if (sysinfo_uninstall_app(&apps_[idx], msg, sizeof(msg))) {
                appsCount_ = sysinfo_list_apps(apps_, 512);
                renderApps();
            }
            notify(msg);
        });
        bar->addWidget(appsSearch_, 1); bar->addWidget(run); bar->addWidget(rem);
        lay->addLayout(bar);

        appsTable_ = new QTableWidget(0, 3);
        appsTable_->setHorizontalHeaderLabels({"Application", "Source", "Description"});
        appsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        appsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        appsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        lay->addWidget(appsTable_, 1);
        appsCount_ = sysinfo_list_apps(apps_, 512);
        renderApps();
        return p;
    }

    void renderServices() {
        QString q = svcSearch_->text().trimmed().toLower();
        bool optOnly = svcOptOnly_->isChecked();
        svcTable_->setRowCount(0);
        for (int i = 0; i < svcCount_; i++) {
            if (optOnly && !services_[i].is_optional) continue;
            QString u = QString::fromUtf8(services_[i].unit);
            QString d = QString::fromUtf8(services_[i].description);
            if (!q.isEmpty() && !u.toLower().contains(q) && !d.toLower().contains(q)) continue;
            int r = svcTable_->rowCount();
            svcTable_->insertRow(r);
            svcTable_->setItem(r, 0, new QTableWidgetItem(u));
            svcTable_->setItem(r, 1, new QTableWidgetItem(QString::fromUtf8(services_[i].active)));
            svcTable_->setItem(r, 2, new QTableWidgetItem(services_[i].is_optional ? "Optional" : "Core"));
            svcTable_->setItem(r, 3, new QTableWidgetItem(d));
        }
    }

    QWidget *buildServices() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Services", "Monitor systemd services & filter optional background units"));
        auto *bar = new QHBoxLayout();
        svcSearch_ = new QLineEdit();
        svcSearch_->setPlaceholderText("Filter systemd units...");
        connect(svcSearch_, &QLineEdit::textChanged, this, [this]() { renderServices(); });
        svcOptOnly_ = new QCheckBox("Optional only");
        connect(svcOptOnly_, &QCheckBox::toggled, this, [this]() { renderServices(); });
        bar->addWidget(svcSearch_, 1); bar->addWidget(svcOptOnly_);
        lay->addLayout(bar);

        svcTable_ = new QTableWidget(0, 4);
        svcTable_->setHorizontalHeaderLabels({"Unit", "State", "Type", "Description"});
        svcTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
        svcTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        svcTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        lay->addWidget(svcTable_, 1);

        auto *act = new QHBoxLayout();
        for (const auto &pair : std::initializer_list<std::pair<const char*, const char*>>{
                 {"Start","start"},{"Restart","restart"},{"Stop","stop"},{"Enable Boot","enable"},{"Disable Boot","disable"}}) {
            auto *b = new QPushButton(pair.first);
            b->setObjectName((std::strcmp(pair.second, "stop") == 0 || std::strcmp(pair.second, "disable") == 0) ? "DangerBtn" : "PrimaryBtn");
            connect(b, &QPushButton::clicked, this, [this, a = pair.second]() {
                int r = svcTable_->currentRow();
                if (r < 0) { notify("Select a service first."); return; }
                char msg[160];
                sysinfo_control_service(svcTable_->item(r, 0)->text().toUtf8().constData(), a, msg, sizeof(msg));
                notify(msg);
                svcCount_ = sysinfo_list_services(services_, 512);
                renderServices();
            });
            act->addWidget(b);
        }
        act->addStretch();
        lay->addLayout(act);
        svcCount_ = sysinfo_list_services(services_, 512);
        renderServices();
        return p;
    }

    QWidget *buildBoost() {
        auto *scroll = new QScrollArea(); scroll->setWidgetResizable(true);
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Boost", "Ultimate Performance, CPU governor, Gaming Mode & VM tuning"));

        auto *pwr = new QFrame(); pwr->setObjectName("Card");
        auto *pl = new QHBoxLayout(pwr);
        auto *t = new QLabel("Power Plan"); t->setObjectName("CardTitle");
        pl->addWidget(t); pl->addStretch();
        for (const char *prof : {"power-saver", "balanced", "performance"}) {
            auto *b = new QPushButton(prof); b->setObjectName("SecondaryBtn");
            connect(b, &QPushButton::clicked, this, [this, prof]() {
                char msg[128]; sysinfo_set_power_profile(prof, msg, sizeof(msg)); notify(msg);
            });
            pl->addWidget(b);
        }
        lay->addWidget(pwr);

        auto *gov = new QFrame(); gov->setObjectName("Card");
        auto *gl = new QHBoxLayout(gov);
        char cgov[64]; sysinfo_get_cpu_governor(cgov, sizeof(cgov));
        auto *gt = new QLabel(QString("CPU Governor (%1) · GameMode: %2").arg(cgov, sysinfo_gamemode_available() ? "Installed" : "None"));
        gt->setObjectName("CardTitle");
        gl->addWidget(gt); gl->addStretch();
        for (const char *g : {"powersave", "schedutil", "performance"}) {
            auto *b = new QPushButton(g); b->setObjectName("SecondaryBtn");
            connect(b, &QPushButton::clicked, this, [this, g]() {
                char msg[128]; sysinfo_set_cpu_governor(g, msg, sizeof(msg)); notify(msg);
            });
            gl->addWidget(b);
        }
        lay->addWidget(gov);

        auto *vm = new QFrame(); vm->setObjectName("Card");
        auto *vl = new QVBoxLayout(vm);
        int cur = sysinfo_get_swappiness();
        auto *lbl = new QLabel(QString("Kernel Swappiness: %1").arg(cur)); lbl->setObjectName("CardTitle");
        auto *row = new QHBoxLayout();
        auto *slider = new QSlider(Qt::Horizontal); slider->setRange(0, 100); slider->setValue(cur);
        connect(slider, &QSlider::valueChanged, this, [lbl](int v) { lbl->setText(QString("Kernel Swappiness: %1").arg(v)); });
        auto *apply = new QPushButton("Apply"); apply->setObjectName("PrimaryBtn");
        connect(apply, &QPushButton::clicked, this, [this, slider]() {
            char msg[128]; sysinfo_set_swappiness(slider->value(), msg, sizeof(msg)); notify(msg);
        });
        row->addWidget(slider, 1); row->addWidget(apply);

        int vfs = sysinfo_get_vfs_cache_pressure();
        auto *vlbl = new QLabel(QString("VFS Cache Pressure: %1").arg(vfs)); vlbl->setObjectName("CardTitle");
        auto *vrow = new QHBoxLayout();
        auto *vsl = new QSlider(Qt::Horizontal); vsl->setRange(10, 200); vsl->setValue(vfs);
        connect(vsl, &QSlider::valueChanged, this, [vlbl](int v) { vlbl->setText(QString("VFS Cache Pressure: %1").arg(v)); });
        auto *vapp = new QPushButton("Apply"); vapp->setObjectName("PrimaryBtn");
        connect(vapp, &QPushButton::clicked, this, [this, vsl]() {
            char msg[128]; sysinfo_set_vfs_cache_pressure(vsl->value(), msg, sizeof(msg)); notify(msg);
        });
        vrow->addWidget(vsl, 1); vrow->addWidget(vapp);

        vl->addWidget(lbl); vl->addLayout(row); vl->addWidget(vlbl); vl->addLayout(vrow);
        lay->addWidget(vm);
        lay->addStretch();
        scroll->setWidget(p);
        return scroll;
    }

    void refreshHealth() {
        char s1[32], s2[32];
        sysinfo_format_bytes(sysinfo_dir_size(trashDir_), s1, sizeof(s1));
        sysinfo_format_bytes(sysinfo_dir_size(thumbDir_), s2, sizeof(s2));
        trashLbl_->setText(QString("Current size: %1").arg(s1));
        thumbLbl_->setText(QString("Current size: %1").arg(s2));
        int f = sysinfo_failed_units_count();
        failedLbl_->setText(f == 0 ? "Systemd Status: All units healthy (0 failed)" : QString("Systemd Status: %1 failed unit(s)").arg(f));
    }

    QWidget *buildHealth() {
        auto *scroll = new QScrollArea(); scroll->setWidgetResizable(true);
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Health", "Junk cleaner, SSD TRIM, Package Integrity (SFC) & Repair"));

        auto addClean = [&](const char *title, const char *btnTxt, const char *dir, QLabel **lbl) {
            auto *c = new QFrame(); c->setObjectName("Card");
            auto *r = new QHBoxLayout(c);
            auto *col = new QVBoxLayout();
            auto *tl = new QLabel(title); tl->setObjectName("CardTitle");
            *lbl = new QLabel("..."); (*lbl)->setObjectName("CardSub");
            col->addWidget(tl); col->addWidget(*lbl);
            auto *b = new QPushButton(btnTxt); b->setObjectName("DangerBtn");
            connect(b, &QPushButton::clicked, this, [this, dir]() {
                char msg[128]; sysinfo_clear_dir(dir, msg, sizeof(msg)); notify(msg); refreshHealth();
            });
            r->addLayout(col, 1); r->addWidget(b);
            lay->addWidget(c);
        };
        addClean("User Trash", "Empty Trash", trashDir_, &trashLbl_);
        addClean("Thumbnail Cache", "Clear Thumbnails", thumbDir_, &thumbLbl_);

        auto *rep = new QFrame(); rep->setObjectName("Card");
        auto *rg = new QGridLayout(rep);
        struct Tool { const char *lbl; bool (*fn)(char *, size_t); const char *obj; };
        Tool tools[6] = {
            {"Verify Packages (SFC)", sysinfo_check_pkg_integrity, "PrimaryBtn"},
            {"Optimize SSD (TRIM)", sysinfo_run_fstrim, "PrimaryBtn"},
            {"Vacuum Journal Logs", sysinfo_vacuum_journal, "SecondaryBtn"},
            {"Clean Package Cache", sysinfo_clean_pkg_cache, "SecondaryBtn"},
            {"Rebuild Icon Cache", sysinfo_rebuild_icon_cache, "SecondaryBtn"},
            {"Check System Updates", sysinfo_check_updates, "SecondaryBtn"},
        };
        for (int i = 0; i < 6; i++) {
            auto *b = new QPushButton(tools[i].lbl); b->setObjectName(tools[i].obj);
            connect(b, &QPushButton::clicked, this, [this, fn = tools[i].fn]() {
                char msg[160]; fn(msg, sizeof(msg)); notify(msg);
            });
            rg->addWidget(b, i / 2, i % 2);
        }
        lay->addWidget(rep);

        auto *diag = new QFrame(); diag->setObjectName("Card");
        auto *dl = new QHBoxLayout(diag);
        failedLbl_ = new QLabel("..."); failedLbl_->setObjectName("CardTitle");
        auto *dns = new QPushButton("Flush DNS"); dns->setObjectName("PrimaryBtn");
        connect(dns, &QPushButton::clicked, this, [this]() {
            char msg[128]; sysinfo_flush_dns(msg, sizeof(msg)); notify(msg);
        });
        dl->addWidget(failedLbl_, 1); dl->addWidget(dns);
        lay->addWidget(diag);
        lay->addStretch();
        refreshHealth();
        scroll->setWidget(p);
        return scroll;
    }

    QWidget *buildTweaks() {
        auto *scroll = new QScrollArea(); scroll->setWidgetResizable(true);
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Tweaks", "Desktop personalization, privacy, telemetry & configuration profiles"));

        auto *c = new QFrame(); c->setObjectName("Card");
        auto *cl = new QVBoxLayout(c);
        auto addTweak = [&](const char *lbl, const char *schema, const char *key, const char *onv, const char *offv) {
            auto *cb = new QCheckBox(lbl);
            char cur[64] = {0};
            if (sysinfo_gsettings_get(schema, key, cur, sizeof(cur))) cb->setChecked(std::strcmp(cur, onv) == 0);
            connect(cb, &QCheckBox::toggled, this, [this, schema, key, onv, offv](bool checked) {
                char msg[128]; sysinfo_gsettings_set(schema, key, checked ? onv : offv, msg, sizeof(msg)); notify(msg);
            });
            cl->addWidget(cb);
        };
        addTweak("Enable Dark Mode", "org.gnome.desktop.interface", "color-scheme", "'prefer-dark'", "'default'");
        addTweak("Show seconds in top bar clock", "org.gnome.desktop.interface", "clock-show-seconds", "true", "false");
        addTweak("Enable desktop animations", "org.gnome.desktop.interface", "enable-animations", "true", "false");
        addTweak("Enable Hot Corners", "org.gnome.desktop.interface", "enable-hot-corners", "true", "false");
        addTweak("Flat Mouse Acceleration (Gaming)", "org.gnome.desktop.peripherals.mouse", "accel-profile", "'flat'", "'default'");
        addTweak("Show Hidden Files in File Manager", "org.gtk.Settings.FileChooser", "show-hidden", "true", "false");
        addTweak("Remember recent files (Privacy)", "org.gnome.desktop.privacy", "remember-recent-files", "true", "false");
        addTweak("Send technical crash telemetry", "org.gnome.desktop.privacy", "report-technical-problems", "true", "false");
        lay->addWidget(c);

        auto *prof = new QFrame(); prof->setObjectName("Card");
        auto *pl = new QHBoxLayout(prof);
        auto *pt = new QLabel("Configuration Profile"); pt->setObjectName("CardTitle");
        auto *eb = new QPushButton("Export Profile"); eb->setObjectName("PrimaryBtn");
        connect(eb, &QPushButton::clicked, this, [this]() { char m[128]; sysinfo_export_profile(m, sizeof(m)); notify(m); });
        auto *ib = new QPushButton("Restore Profile"); ib->setObjectName("SecondaryBtn");
        connect(ib, &QPushButton::clicked, this, [this]() { char m[128]; sysinfo_import_profile(m, sizeof(m)); notify(m); });
        pl->addWidget(pt, 1); pl->addWidget(eb); pl->addWidget(ib);
        lay->addWidget(prof);

        auto *fwCard = new QFrame(); fwCard->setObjectName("Card");
        auto *fl = new QVBoxLayout(fwCard);
        char fw[128]; sysinfo_firewall_status(fw, sizeof(fw));
        auto *ft = new QLabel("Security & Firewall"); ft->setObjectName("CardTitle");
        auto *fv = new QLabel(fw); fv->setObjectName("CardSub");
        fl->addWidget(ft); fl->addWidget(fv);
        lay->addWidget(fwCard);
        lay->addStretch();
        scroll->setWidget(p);
        return scroll;
    }

    QWidget *buildEditor() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("File Editor", "Open, edit, and save any text or config file"));
        auto *bar = new QHBoxLayout();
        auto *pathEd = new QLineEdit("/tmp/lintoys_note.txt");
        auto *textEd = new QPlainTextEdit();
        textEd->setStyleSheet("background:#151822; border:1px solid rgba(255,255,255,0.1); border-radius:10px; font-family:monospace;");
        auto *openB = new QPushButton("Open"); openB->setObjectName("SecondaryBtn");
        auto *saveB = new QPushButton("Save"); saveB->setObjectName("PrimaryBtn");
        connect(openB, &QPushButton::clicked, this, [this, pathEd, textEd]() {
            char msg[160];
            char *txt = sysinfo_read_file(pathEd->text().toUtf8().constData(), msg, sizeof(msg));
            if (txt) { textEd->setPlainText(QString::fromUtf8(txt)); std::free(txt); }
            notify(msg);
        });
        connect(saveB, &QPushButton::clicked, this, [this, pathEd, textEd]() {
            char msg[160];
            QByteArray bytes = textEd->toPlainText().toUtf8();
            sysinfo_write_file(pathEd->text().toUtf8().constData(), bytes.constData(), msg, sizeof(msg));
            notify(msg);
        });
        bar->addWidget(pathEd, 1); bar->addWidget(openB); bar->addWidget(saveB);
        lay->addLayout(bar);
        lay->addWidget(textEd, 1);
        return p;
    }

    QWidget *buildMedia() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Media & YouTube", "Master volume control & YouTube client emulator (Video / Audio-only)"));

        auto *vc = new QFrame(); vc->setObjectName("Card");
        auto *vl = new QVBoxLayout(vc);
        int curV = sysinfo_get_volume();
        auto *vlbl = new QLabel(QString("Master Volume: %1%").arg(curV)); vlbl->setObjectName("CardTitle");
        auto *vsl = new QSlider(Qt::Horizontal); vsl->setRange(0, 100); vsl->setValue(curV);
        auto syncV = [vlbl, vsl](int v) { vlbl->setText(QString("Master Volume: %1%").arg(v)); vsl->setValue(v); };
        auto *vrow = new QHBoxLayout();
        auto *bDn = new QPushButton("Vol -10%"); bDn->setObjectName("SecondaryBtn");
        auto *bUp = new QPushButton("Vol +10%"); bUp->setObjectName("SecondaryBtn");
        auto *bMt = new QPushButton("Mute / Unmute"); bMt->setObjectName("DangerBtn");
        auto *bAp = new QPushButton("Set Slider"); bAp->setObjectName("PrimaryBtn");
        connect(bDn, &QPushButton::clicked, this, [this, syncV]() { char m[128]; sysinfo_adjust_volume(-10, m, sizeof(m)); syncV(sysinfo_get_volume()); notify(m); });
        connect(bUp, &QPushButton::clicked, this, [this, syncV]() { char m[128]; sysinfo_adjust_volume(10, m, sizeof(m)); syncV(sysinfo_get_volume()); notify(m); });
        connect(bMt, &QPushButton::clicked, this, [this]() { char m[128]; sysinfo_toggle_mute(m, sizeof(m)); notify(m); });
        connect(bAp, &QPushButton::clicked, this, [this, vsl, syncV]() { char m[128]; sysinfo_set_volume(vsl->value(), m, sizeof(m)); syncV(vsl->value()); notify(m); });
        vrow->addWidget(bDn); vrow->addWidget(bUp); vrow->addWidget(bMt); vrow->addWidget(bAp); vrow->addStretch();
        vl->addWidget(vlbl); vl->addWidget(vsl); vl->addLayout(vrow);
        lay->addWidget(vc);

        auto *yc = new QFrame(); yc->setObjectName("Card");
        auto *yl = new QVBoxLayout(yc);
        auto *yt = new QLabel("YouTube"); yt->setObjectName("CardTitle");
        auto *yr1 = new QHBoxLayout();
        auto *yUrl = new QLineEdit(); yUrl->setPlaceholderText("Search or URL");
        auto *yCli = new QComboBox(); yCli->addItems({"android", "ios", "web"});
        yr1->addWidget(yUrl, 1); yr1->addWidget(yCli);

        auto *yTable = new QTableWidget(0, 3);
        yTable->setHorizontalHeaderLabels({"Title", "Channel", "Duration"});
        yTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        yTable->setSelectionBehavior(QAbstractItemView::SelectRows);
        yTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

        auto *ytItems = new std::array<YtVideoItem, 16>{};
        auto *ytCount = new int(0);
        auto *lastId = new QString();
        auto *lastTitle = new QString();

        auto fillTable = [yTable, ytItems, ytCount]() {
            yTable->setRowCount(*ytCount);
            for (int i = 0; i < *ytCount; i++) {
                yTable->setItem(i, 0, new QTableWidgetItem(QString::fromUtf8((*ytItems)[i].title)));
                yTable->setItem(i, 1, new QTableWidgetItem(QString::fromUtf8((*ytItems)[i].channel)));
                yTable->setItem(i, 2, new QTableWidgetItem(QString::fromUtf8((*ytItems)[i].duration)));
            }
        };

        auto *yr2 = new QHBoxLayout();
        auto *bSrc = new QPushButton(svgIcon(SVG_SEARCH), "Search"); bSrc->setObjectName("PrimaryBtn");
        auto *bHom = new QPushButton(svgIcon(SVG_HOME), "Home"); bHom->setObjectName("SecondaryBtn");
        auto *bRec = new QPushButton(svgIcon(SVG_RELATED), "Related"); bRec->setObjectName("SecondaryBtn");
        auto *bVid = new QPushButton(svgIcon(SVG_MEDIA), "Video"); bVid->setObjectName("PrimaryBtn");
        auto *bAud = new QPushButton(svgIcon(SVG_MUSIC), "Music"); bAud->setObjectName("SecondaryBtn");
        auto *bStp = new QPushButton(svgIcon(SVG_STOP), "Stop"); bStp->setObjectName("DangerBtn");

        connect(bSrc, &QPushButton::clicked, this, [this, yUrl, ytItems, ytCount, fillTable]() {
            QString q = yUrl->text().trimmed();
            if (q.isEmpty()) { notify("Enter a search query first."); return; }
            notify("Searching YouTube..."); QApplication::processEvents();
            *ytCount = yt_engine_search(q.toUtf8().constData(), ytItems->data(), 12);
            fillTable();
            notify(QString("Found %1 video(s)").arg(*ytCount).toUtf8().constData());
        });
        connect(bHom, &QPushButton::clicked, this, [this, ytItems, ytCount, fillTable]() {
            notify("Loading Home Feed..."); QApplication::processEvents();
            *ytCount = yt_engine_home_feed(ytItems->data(), 12);
            fillTable();
            notify(QString("Home Feed loaded (%1 videos)").arg(*ytCount).toUtf8().constData());
        });
        connect(bRec, &QPushButton::clicked, this, [this, yTable, ytItems, ytCount, lastId, lastTitle, fillTable]() {
            int r = yTable->currentRow();
            QByteArray id = (r >= 0 && r < *ytCount) ? QByteArray((*ytItems)[r].id) : lastId->toUtf8();
            QByteArray ti = (r >= 0 && r < *ytCount) ? QByteArray((*ytItems)[r].title) : lastTitle->toUtf8();
            notify("Loading Recommended videos..."); QApplication::processEvents();
            *ytCount = yt_engine_recommended(id.constData(), ti.constData(), ytItems->data(), 12);
            fillTable();
            notify(QString("Loaded %1 recommended video(s)").arg(*ytCount).toUtf8().constData());
        });
        auto doPlay = [this, yTable, yUrl, yCli, ytItems, ytCount, lastId, lastTitle](bool audioOnly) {
            int r = yTable->currentRow();
            QByteArray target = yUrl->text().toUtf8();
            if (r >= 0 && r < *ytCount) {
                target = QByteArray((*ytItems)[r].id);
                *lastId = QString::fromUtf8((*ytItems)[r].id);
                *lastTitle = QString::fromUtf8((*ytItems)[r].title);
            }
            char m[160];
            sysinfo_youtube_play(target.constData(), yCli->currentText().toUtf8().constData(), audioOnly, m, sizeof(m));
            notify(m);
        };
        connect(bVid, &QPushButton::clicked, this, [doPlay]() { doPlay(false); });
        connect(bAud, &QPushButton::clicked, this, [doPlay]() { doPlay(true); });
        connect(bStp, &QPushButton::clicked, this, [this]() { char m[128]; sysinfo_youtube_stop(m, sizeof(m)); notify(m); });

        yr2->addWidget(bSrc); yr2->addWidget(bHom); yr2->addWidget(bRec);
        yr2->addWidget(bVid); yr2->addWidget(bAud); yr2->addWidget(bStp); yr2->addStretch();
        yl->addWidget(yt); yl->addLayout(yr1); yl->addLayout(yr2); yl->addWidget(yTable, 1);
        lay->addWidget(yc, 1);
        return p;
    }

    QWidget *buildGames() {
        auto *scroll = new QScrollArea(); scroll->setWidgetResizable(true);
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Games", "Built-in quick mini-games right inside the Dynamic Island"));

        /* Tic-Tac-Toe */
        auto *tc = new QFrame(); tc->setObjectName("Card");
        auto *tl = new QVBoxLayout(tc);
        auto *tStat = new QLabel("Tic-Tac-Toe (XOX) — Your turn (X)"); tStat->setObjectName("CardTitle");
        auto *board = new std::array<char, 9>{};
        auto *over = new bool(false);
        auto *btns = new std::array<QPushButton*, 9>{};
        auto *tgrid = new QGridLayout();
        auto checkWin = [board]() -> char {
            static const int L[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};
            for (auto &l : L) if ((*board)[l[0]] && (*board)[l[0]] == (*board)[l[1]] && (*board)[l[0]] == (*board)[l[2]]) return (*board)[l[0]];
            return 0;
        };
        for (int i = 0; i < 9; i++) {
            auto *b = new QPushButton(" "); b->setObjectName("SecondaryBtn"); b->setFixedSize(56, 40);
            (*btns)[i] = b;
            connect(b, &QPushButton::clicked, this, [i, board, over, btns, tStat, checkWin]() {
                if (*over || (*board)[i]) return;
                (*board)[i] = 'X'; (*btns)[i]->setText("X");
                if (checkWin() == 'X') { *over = true; tStat->setText("You Win"); return; }
                int empty[9], ec = 0;
                for (int k = 0; k < 9; k++) if (!(*board)[k]) empty[ec++] = k;
                if (ec == 0) { *over = true; tStat->setText("Draw!"); return; }
                int c = empty[QRandomGenerator::global()->bounded(ec)];
                (*board)[c] = 'O'; (*btns)[c]->setText("O");
                if (checkWin() == 'O') { *over = true; tStat->setText("CPU Wins!"); }
            });
            tgrid->addWidget(b, i / 3, i % 3);
        }
        auto *tRes = new QPushButton("Reset"); tRes->setObjectName("SecondaryBtn");
        connect(tRes, &QPushButton::clicked, this, [board, over, btns, tStat]() {
            board->fill(0); *over = false;
            for (auto *b : *btns) b->setText(" ");
            tStat->setText("Your turn (X)");
        });
        auto *th = new QHBoxLayout(); th->addWidget(tStat, 1); th->addWidget(tRes);
        tl->addLayout(th); tl->addLayout(tgrid);
        lay->addWidget(tc);

        /* Number Guess */
        auto *gc = new QFrame(); gc->setObjectName("Card");
        auto *gl = new QVBoxLayout(gc);
        auto *gStat = new QLabel("Number Guess (1–100): Take a guess!"); gStat->setObjectName("CardTitle");
        auto *gEd = new QLineEdit(); gEd->setPlaceholderText("1 - 100");
        auto *gBtn = new QPushButton("Guess"); gBtn->setObjectName("PrimaryBtn");
        auto *target = new int(QRandomGenerator::global()->bounded(1, 101));
        auto *tries = new int(0);
        connect(gBtn, &QPushButton::clicked, this, [gEd, gStat, target, tries]() {
            int v = gEd->text().toInt();
            if (v < 1 || v > 100) { gStat->setText("Enter 1–100"); return; }
            (*tries)++;
            if (v == *target) {
                gStat->setText(QString("Correct! %1 in %2 tries! New number ready.").arg(v).arg(*tries));
                *target = QRandomGenerator::global()->bounded(1, 101); *tries = 0;
            } else {
                gStat->setText(v < *target ? QString("Higher (Tries: %1)").arg(*tries) : QString("Lower (Tries: %1)").arg(*tries));
            }
        });
        auto *gr = new QHBoxLayout(); gr->addWidget(gEd, 1); gr->addWidget(gBtn);
        gl->addWidget(gStat); gl->addLayout(gr);
        lay->addWidget(gc);

        /* Reaction Speed Test */
        auto *rc = new QFrame(); rc->setObjectName("Card");
        auto *rl = new QHBoxLayout(rc);
        auto *rStat = new QLabel("Reaction Speed Test — Click Start"); rStat->setObjectName("CardTitle");
        auto *rBtn = new QPushButton("Start Reaction Test"); rBtn->setObjectName("PrimaryBtn");
        auto *rState = new int(0);
        auto *rTimer = new QElapsedTimer();
        auto *rDelay = new QTimer(this); rDelay->setSingleShot(true);
        connect(rDelay, &QTimer::timeout, this, [rState, rTimer, rBtn, rStat]() {
            *rState = 2; rTimer->start(); rBtn->setText("CLICK NOW"); rStat->setText("GO");
        });
        connect(rBtn, &QPushButton::clicked, this, [rState, rTimer, rDelay, rBtn, rStat]() {
            if (*rState == 0) {
                *rState = 1; rBtn->setText("Wait..."); rStat->setText("Ready...");
                rDelay->start(QRandomGenerator::global()->bounded(1200, 3000));
            } else if (*rState == 1) {
                rDelay->stop(); *rState = 0; rBtn->setText("Start"); rStat->setText("Too early");
            } else {
                qint64 ms = rTimer->elapsed(); *rState = 0; rBtn->setText("Retry");
                rStat->setText(QString("%1 ms").arg(ms));
            }
        });
        rl->addWidget(rStat, 1); rl->addWidget(rBtn);
        lay->addWidget(rc);

        lay->addStretch();
        scroll->setWidget(p);
        return scroll;
    }

    void refreshStats() {
        SystemStats st;
        sysinfo_snapshot(&st);
        island_->telemetry->setText(QString("CPU %1% · RAM %2%").arg(int(st.cpu_percent)).arg(int(st.ram_percent)));
        scoreLbl_->setText(QString("Health Score: %1/100").arg(st.health_score));
        cpuVal_->setText(QString("%1%").arg(int(st.cpu_percent)));
        cpuBar_->setValue(int(st.cpu_percent));
        cpuSub_->setText(st.has_temp ? QString("%1 threads · %2°C").arg(st.cpu_cores).arg(st.cpu_temp_c, 0, 'f', 1)
                                     : QString("%1 threads").arg(st.cpu_cores));
        ramVal_->setText(QString("%1%").arg(int(st.ram_percent)));
        ramBar_->setValue(int(st.ram_percent));
        ramSub_->setText(QString("%1 / %2 GB").arg(st.ram_used_gb, 0, 'f', 1).arg(st.ram_total_gb, 0, 'f', 1));
        diskVal_->setText(QString("%1%").arg(int(st.disk_percent)));
        diskBar_->setValue(int(st.disk_percent));
        diskSub_->setText(QString("%1 / %2 GB").arg(st.disk_used_gb, 0, 'f', 1).arg(st.disk_total_gb, 0, 'f', 1));
        netVal_->setText(QString("RX %1 KB/s").arg(int(st.net_rx_kbs)));
        netBar_->setValue(std::min(100, int((st.net_rx_kbs + st.net_tx_kbs) / 20.0)));
        netSub_->setText(QString("TX %1 KB/s").arg(int(st.net_tx_kbs)));

        specLbl_[0]->setText(st.os_name);
        specLbl_[1]->setText(st.kernel);
        specLbl_[2]->setText(st.desktop_env);
        specLbl_[3]->setText(QString::fromUtf8(st.cpu_model).left(38));
        specLbl_[4]->setText(QString::fromUtf8(st.gpu_model).left(38));
        specLbl_[5]->setText(QString("%1 (%2)").arg(st.hostname, st.ip_address));
        specLbl_[6]->setText(st.uptime_str);
    }
};

int main(int argc, char **argv) {
    bool startExpanded = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("LinToys Qt 1.1.0 (C Core + Qt6 Widgets)\n");
            return 0;
        }
        if (std::strcmp(argv[i], "--expanded") == 0) startExpanded = true;
    }
    sysinfo_init();
    QApplication app(argc, argv);
    app.setApplicationName("LinToys");
    LinToysQtWindow win;
    win.show();
    if (startExpanded) win.toggleMenu();
    return app.exec();
}
