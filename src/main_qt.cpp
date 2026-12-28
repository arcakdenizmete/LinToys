#include <QApplication>
#include <QCheckBox>
#include <QEasingCurve>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScreen>
#include <QSlider>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "sysinfo.h"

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

        auto *brand = new QLabel("◆ LinToys Qt");
        brand->setObjectName("Brand");
        telemetry = new QLabel("CPU 0% · RAM 0%");
        telemetry->setObjectName("Telemetry");
        chevron = new QLabel("▾");
        chevron->setObjectName("Chevron");

        closeDot = new QPushButton("×");
        closeDot->setObjectName("RedCloseDot");
        closeDot->setToolTip("Close LinToys");
        closeDot->setCursor(Qt::PointingHandCursor);
        connect(closeDot, &QPushButton::clicked, this, [cb = std::move(closeCb)]() { cb(); });

        lay->addWidget(brand);
        lay->addWidget(telemetry);
        lay->addStretch();
        lay->addWidget(chevron);
        lay->addWidget(closeDot);
    }

    void setExpanded(bool exp) {
        setProperty("expanded", exp ? "true" : "false");
        chevron->setText(exp ? "▴" : "▾");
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
    static constexpr int COLLAPSED_W = 320;
    static constexpr int COLLAPSED_H = 44;
    static constexpr int EXPANDED_W = 920;
    static constexpr int EXPANDED_H = 620;

    bool expanded_ = false;
    IslandBar *island_;
    QFrame *panel_;
    QStackedWidget *stack_;
    QLabel *toast_;
    QTimer *toastTimer_;
    QPropertyAnimation *anim_;
    QPushButton *navBtns_[6];

    QLabel *cpuVal_, *cpuSub_, *ramVal_, *ramSub_, *diskVal_, *diskSub_, *netVal_, *netSub_;
    QProgressBar *cpuBar_, *ramBar_, *diskBar_, *netBar_;
    QLabel *specLbl_[6];

    QTableWidget *appsTable_;
    QLineEdit *appsSearch_;
    AppEntry apps_[512];
    int appsCount_ = 0;

    QTableWidget *svcTable_;
    QLineEdit *svcSearch_;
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

        island_ = new IslandBar([this]() { toggleMenu(); }, [this]() { qApp->quit(); });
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

        const char *navNames[6] = {"⌂  Home", "⊞  Apps", "⚙  Services", "⚡  Boost", "♥  Health", "✦  Tweaks"};
        for (int i = 0; i < 6; i++) {
            navBtns_[i] = new QPushButton(navNames[i]);
            navBtns_[i]->setObjectName("NavBtn");
            navBtns_[i]->setCursor(Qt::PointingHandCursor);
            connect(navBtns_[i], &QPushButton::clicked, this, [this, i]() { selectTab(i); });
            sLay->addWidget(navBtns_[i]);
        }
        sLay->addStretch();
        auto *hint = new QLabel("Click island to collapse\nRed circle to exit");
        hint->setObjectName("CardSub");
        hint->setAlignment(Qt::AlignCenter);
        sLay->addWidget(hint);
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
        toastTimer_->start(3500);
    }

    void selectTab(int idx) {
        stack_->setCurrentIndex(idx);
        for (int i = 0; i < 6; i++) {
            navBtns_[i]->setProperty("active", i == idx ? "true" : "false");
            navBtns_[i]->style()->unpolish(navBtns_[i]);
            navBtns_[i]->style()->polish(navBtns_[i]);
        }
    }

    QWidget *makeHeader(const char *t, const char *s) {
        auto *w = new QWidget();
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(2);
        auto *tl = new QLabel(t); tl->setObjectName("PageTitle");
        auto *sl = new QLabel(s); sl->setObjectName("PageSub");
        l->addWidget(tl);
        l->addWidget(sl);
        return w;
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
        lay->setSpacing(12);
        lay->addWidget(makeHeader("Home", "Real-time Linux telemetry (C core + Qt6 frontend)"));

        auto *grid = new QGridLayout();
        grid->setSpacing(10);
        grid->addWidget(makeMetric("CPU Usage", &cpuVal_, &cpuSub_, &cpuBar_), 0, 0);
        grid->addWidget(makeMetric("Memory", &ramVal_, &ramSub_, &ramBar_), 0, 1);
        grid->addWidget(makeMetric("Root Storage", &diskVal_, &diskSub_, &diskBar_), 1, 0);
        grid->addWidget(makeMetric("Network I/O", &netVal_, &netSub_, &netBar_), 1, 1);
        lay->addLayout(grid);

        auto *spec = new QFrame(); spec->setObjectName("Card");
        auto *sg = new QGridLayout(spec);
        const char *keys[6] = {"OS", "Kernel", "Desktop", "CPU", "Host / IP", "Uptime"};
        for (int i = 0; i < 6; i++) {
            auto *k = new QLabel(keys[i]); k->setObjectName("CardTitle");
            specLbl_[i] = new QLabel("—");
            sg->addWidget(k, i / 2, (i % 2) * 2);
            sg->addWidget(specLbl_[i], i / 2, (i % 2) * 2 + 1);
        }
        lay->addWidget(spec);
        lay->addStretch();
        return p;
    }

    void renderApps() {
        QString q = appsSearch_->text().trimmed().toLower();
        appsTable_->setRowCount(0);
        for (int i = 0; i < appsCount_; i++) {
            QString name = QString::fromUtf8(apps_[i].name);
            QString comment = QString::fromUtf8(apps_[i].comment);
            if (!q.isEmpty() && !name.toLower().contains(q) && !comment.toLower().contains(q)) continue;
            int r = appsTable_->rowCount();
            appsTable_->insertRow(r);
            auto *it = new QTableWidgetItem(name);
            it->setData(Qt::UserRole, QString::fromUtf8(apps_[i].exec_cmd));
            appsTable_->setItem(r, 0, it);
            appsTable_->setItem(r, 1, new QTableWidgetItem(QString::fromUtf8(apps_[i].source)));
            appsTable_->setItem(r, 2, new QTableWidgetItem(comment));
        }
    }

    QWidget *buildApps() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Apps", "Inspect and launch installed Linux applications"));
        auto *bar = new QHBoxLayout();
        appsSearch_ = new QLineEdit();
        appsSearch_->setPlaceholderText("Search installed apps...");
        connect(appsSearch_, &QLineEdit::textChanged, this, [this]() { renderApps(); });
        auto *run = new QPushButton("Launch"); run->setObjectName("PrimaryBtn");
        connect(run, &QPushButton::clicked, this, [this]() {
            int r = appsTable_->currentRow();
            if (r < 0) { notify("Select an app first."); return; }
            QByteArray cmd = appsTable_->item(r, 0)->data(Qt::UserRole).toString().toUtf8();
            char msg[128];
            sysinfo_launch_app(cmd.constData(), msg, sizeof(msg));
            notify(msg);
        });
        bar->addWidget(appsSearch_, 1); bar->addWidget(run);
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
        svcTable_->setRowCount(0);
        for (int i = 0; i < svcCount_; i++) {
            QString u = QString::fromUtf8(services_[i].unit);
            QString d = QString::fromUtf8(services_[i].description);
            if (!q.isEmpty() && !u.toLower().contains(q) && !d.toLower().contains(q)) continue;
            int r = svcTable_->rowCount();
            svcTable_->insertRow(r);
            svcTable_->setItem(r, 0, new QTableWidgetItem(u));
            svcTable_->setItem(r, 1, new QTableWidgetItem(QString::fromUtf8(services_[i].active)));
            svcTable_->setItem(r, 2, new QTableWidgetItem(QString::fromUtf8(services_[i].sub)));
            svcTable_->setItem(r, 3, new QTableWidgetItem(d));
        }
    }

    QWidget *buildServices() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Services", "Monitor and control systemd services"));
        svcSearch_ = new QLineEdit();
        svcSearch_->setPlaceholderText("Filter systemd units...");
        connect(svcSearch_, &QLineEdit::textChanged, this, [this]() { renderServices(); });
        lay->addWidget(svcSearch_);
        svcTable_ = new QTableWidget(0, 4);
        svcTable_->setHorizontalHeaderLabels({"Unit", "Active", "Sub", "Description"});
        svcTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
        svcTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        svcTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        lay->addWidget(svcTable_, 1);

        auto *act = new QHBoxLayout();
        for (const auto &pair : std::initializer_list<std::pair<const char*, const char*>>{{"Start","start"},{"Restart","restart"},{"Stop","stop"}}) {
            auto *b = new QPushButton(pair.first);
            b->setObjectName(std::strcmp(pair.second, "stop") == 0 ? "DangerBtn" : "PrimaryBtn");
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
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Boost", "Power profiles and kernel swappiness"));

        auto *pwr = new QFrame(); pwr->setObjectName("Card");
        auto *pl = new QHBoxLayout(pwr);
        auto *t = new QLabel("Power Profile"); t->setObjectName("CardTitle");
        pl->addWidget(t); pl->addStretch();
        for (const char *prof : {"power-saver", "balanced", "performance"}) {
            auto *b = new QPushButton(prof); b->setObjectName("SecondaryBtn");
            connect(b, &QPushButton::clicked, this, [this, prof]() {
                char msg[128]; sysinfo_set_power_profile(prof, msg, sizeof(msg)); notify(msg);
            });
            pl->addWidget(b);
        }
        lay->addWidget(pwr);

        auto *sw = new QFrame(); sw->setObjectName("Card");
        auto *sl = new QVBoxLayout(sw);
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
        sl->addWidget(lbl); sl->addLayout(row);
        lay->addWidget(sw);
        lay->addStretch();
        return p;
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
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Health", "Clean caches and inspect system health"));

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
        return p;
    }

    QWidget *buildTweaks() {
        auto *p = new QWidget();
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->addWidget(makeHeader("Tweaks", "Desktop appearance, privacy, and firewall"));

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
        addTweak("Remember recent files", "org.gnome.desktop.privacy", "remember-recent-files", "true", "false");
        lay->addWidget(c);

        auto *fwCard = new QFrame(); fwCard->setObjectName("Card");
        auto *fl = new QVBoxLayout(fwCard);
        char fw[128]; sysinfo_firewall_status(fw, sizeof(fw));
        auto *ft = new QLabel("Security & Firewall"); ft->setObjectName("CardTitle");
        auto *fv = new QLabel(fw); fv->setObjectName("CardSub");
        fl->addWidget(ft); fl->addWidget(fv);
        lay->addWidget(fwCard);
        lay->addStretch();
        return p;
    }

    void refreshStats() {
        SystemStats st;
        sysinfo_snapshot(&st);
        island_->telemetry->setText(QString("CPU %1% · RAM %2%").arg(int(st.cpu_percent)).arg(int(st.ram_percent)));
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
        netVal_->setText(QString("↓ %1 KB/s").arg(int(st.net_rx_kbs)));
        netBar_->setValue(std::min(100, int((st.net_rx_kbs + st.net_tx_kbs) / 20.0)));
        netSub_->setText(QString("↑ %1 KB/s").arg(int(st.net_tx_kbs)));

        specLbl_[0]->setText(st.os_name);
        specLbl_[1]->setText(st.kernel);
        specLbl_[2]->setText(st.desktop_env);
        specLbl_[3]->setText(QString::fromUtf8(st.cpu_model).left(42));
        specLbl_[4]->setText(QString("%1 (%2)").arg(st.hostname, st.ip_address));
        specLbl_[5]->setText(st.uptime_str);
    }
};

int main(int argc, char **argv) {
    bool startExpanded = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("LinToys Qt 1.0.0 (C Core + Qt6 Widgets)\n");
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
