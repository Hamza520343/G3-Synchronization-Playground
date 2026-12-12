#include "grouptab.h"
#include "moduleprocess.h"
#include "experimentdialog.h"
#include "theme.h"
#include "../group/group_ctl.hpp"
#include <QPainter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTimer>
#include <QTime>
#include <QtMath>
#include <signal.h>

FlowView::FlowView(QWidget *p) : QWidget(p) {
    setMinimumSize(460, 300);
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this] { for (int &x : pulse) if (x > 0) x--; update(); });
    t->start(60);
}

void FlowView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor("#111c33"));
    double w = width(), h = height();
    QPointF c[3] = { {w * 0.17, h * 0.30}, {w * 0.83, h * 0.30}, {w * 0.50, h * 0.84} };
    const char *names[3] = {"Member 1\nDining Philosophers", "Member 2\nProducer-Consumer", "Member 3\nReader-Writer + Deadlock"};
    const char *fifo[3] = {"/tmp/g3_m1_m2\nmeal events", "/tmp/g3_m2_m3\nconsumed items", "/tmp/g3_m3_m1\ndeadlock alerts"};
    QSizeF bs(190, 66);
    QPointF G = (c[0] + c[1] + c[2]) / 3;
    auto trim = [&](QPointF u) {             // distance from a box centre to its edge along u
        double tx = std::abs(u.x()) > 1e-6 ? bs.width() / 2 / std::abs(u.x()) : 1e9;
        double ty = std::abs(u.y()) > 1e-6 ? bs.height() / 2 / std::abs(u.y()) : 1e9;
        return std::min(tx, ty) + 10;
    };
    for (int i = 0; i < 3; i++) {
        QPointF a = c[i], b = c[(i + 1) % 3];
        QPointF d = b - a; double len = std::hypot(d.x(), d.y()); QPointF u = d / len, n(-u.y(), u.x());
        QPointF s = a + u * trim(u), e = b - u * trim(u);
        QColor col = Theme::series(i);
        p.setPen(QPen(col, pulse[i] ? 4.5 : 3, Qt::SolidLine, Qt::RoundCap)); p.drawLine(s, e);
        QPolygonF head; head << e << e - u * 14 + n * 7 << e - u * 14 - n * 7;
        p.setPen(Qt::NoPen); p.setBrush(col); p.drawPolygon(head);
        if (pulse[i]) {                       // a message travelling along the FIFO
            double t = 1.0 - pulse[i] / 12.0;
            p.setBrush(Qt::white); p.drawEllipse(s + (e - s) * t, 6, 6);
        }
        QPointF mid = (s + e) / 2;
        if (QPointF::dotProduct(mid - G, n) < 0) n = -n;   // put the label outside the triangle
        QPointF m = mid + n * (42 + 70 * std::abs(n.x()));
        p.setPen(Theme::text());
        p.drawText(QRectF(m.x() - 90, m.y() - 26, 180, 52), Qt::AlignCenter, QString("%1\n%2 messages").arg(fifo[i]).arg(count[i]));
    }
    for (int i = 0; i < 3; i++) {
        QRectF r(c[i].x() - bs.width() / 2, c[i].y() - bs.height() / 2, bs.width(), bs.height());
        QColor border = !running[i] ? Theme::gray() : paused[i] ? Theme::pink() : Theme::green();
        p.setPen(QPen(border, 2.5)); p.setBrush(Theme::card());
        p.drawRoundedRect(r, 12, 12);
        p.setPen(Theme::text());
        QFont f = font(); f.setBold(true); p.setFont(f);
        p.drawText(r.adjusted(4, 2, -4, -14), Qt::AlignCenter, names[i]);
        f.setBold(false); f.setPointSize(8); p.setFont(f);
        p.setPen(border);
        p.drawText(r.adjusted(4, 0, -4, -4), Qt::AlignHCenter | Qt::AlignBottom, !running[i] ? "stopped" : paused[i] ? "paused (SIGSTOP)" : "running");
        p.setFont(font());
    }
}

GroupTab::GroupTab(QList<ModuleProcess *> mods, QWidget *parent) : QWidget(parent), m_mods(mods) {
    auto *root = new QHBoxLayout(this);
    auto *left = new QVBoxLayout;
    auto *ctl = new QGroupBox("Group Control: process groups + killpg()");
    auto *cl = new QVBoxLayout(ctl);
    auto *bl = new QHBoxLayout;
    auto *pause = new QPushButton("⏸ Pause all (SIGSTOP)"); pause->setProperty("kind", "warn");
    auto *resume = new QPushButton("▶ Resume all (SIGCONT)"); resume->setProperty("kind", "ok");
    auto *kill = new QPushButton("✖ Kill all (SIGTERM)"); kill->setProperty("kind", "danger");
    bl->addWidget(pause); bl->addWidget(resume); bl->addWidget(kill);
    cl->addLayout(bl);
    m_table = new QTableWidget(3, 4);
    m_table->setHorizontalHeaderLabels({"Module", "Manager PID", "Worker process group", "Status"});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMaximumHeight(140);
    cl->addWidget(m_table);
    m_last = new QLabel("Each module puts all of its workers in one process group (setpgid). One killpg() call reaches every worker of a group at once.");
    m_last->setWordWrap(true); m_last->setProperty("kind", "stat");
    cl->addWidget(m_last);
    auto *graph = new QPushButton("📈 Graph: time to pause N workers (group signal vs one-by-one)");
    cl->addWidget(graph);
    left->addWidget(ctl);

    auto *fl = new QGroupBox("Integration: FIFOs between the modules");
    auto *fll = new QVBoxLayout(fl);
    m_flow = new FlowView;
    fll->addWidget(m_flow);
    left->addWidget(fl, 1);
    root->addLayout(left, 3);

    auto *right = new QVBoxLayout;
    auto mk = [&](const QString &t, QListWidget *&l) {
        auto *g = new QGroupBox(t); auto *gl = new QVBoxLayout(g);
        l = new QListWidget; gl->addWidget(l); right->addWidget(g);
    };
    mk("Member 1 → Member 2  (meal events)", m_l12);
    mk("Member 2 → Member 3  (consumed item log)", m_l23);
    mk("Member 3 → Member 1  (deadlock alerts + wait-for edges)", m_l31);
    root->addLayout(right, 2);

    connect(pause, &QPushButton::clicked, this, [this] { groupSignal(SIGSTOP, "pause"); });
    connect(resume, &QPushButton::clicked, this, [this] { groupSignal(SIGCONT, "resume"); });
    connect(kill, &QPushButton::clicked, this, [this] { groupSignal(SIGTERM, "kill"); });
    connect(graph, &QPushButton::clicked, this, &GroupTab::runExperiment);
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, &GroupTab::refresh);
    t->start(500);
    refresh();
}

void GroupTab::groupSignal(int sig, const QString &what) {
    std::vector<pid_t> g;
    for (auto *m : m_mods) if (m->isRunning() && m->workerPgid() > 1) g.push_back(m->workerPgid());
    int n = (int)g.size();
    if (!n) { m_last->setText("No module is running."); emit status("No module is running"); return; }
    double ms = sig == SIGSTOP ? GroupController::pause(g) : sig == SIGCONT ? GroupController::resume(g) : GroupController::kill(g);
    for (auto *m : m_mods) if (m->isRunning()) m->paused = (sig == SIGSTOP);
    QString txt = QString("%1: killpg() sent %2 to %3 process group(s) in %4 ms")
                      .arg(what.toUpper(), sig == SIGSTOP ? "SIGSTOP" : sig == SIGCONT ? "SIGCONT" : "SIGTERM")
                      .arg(n).arg(ms, 0, 'f', 3);
    m_last->setText(txt);
    emit status(txt);
    refresh();
}

void GroupTab::refresh() {
    const char *names[3] = {"Dining Philosophers", "Producer-Consumer", "Reader-Writer & Deadlock Lab"};
    for (int i = 0; i < m_mods.size() && i < 3; i++) {
        auto *m = m_mods[i];
        auto set = [&](int c, const QString &s, QColor col = QColor()) {
            auto *it = m_table->item(i, c);
            if (!it) { it = new QTableWidgetItem; m_table->setItem(i, c, it); }
            it->setText(s); if (col.isValid()) it->setForeground(col);
        };
        bool r = m->isRunning();
        set(0, names[i], Theme::series(i));
        set(1, r ? QString::number(m->pid()) : "-");
        set(2, r && m->workerPgid() ? QString::number(m->workerPgid()) : "-");
        set(3, !r ? "stopped" : m->paused ? "paused" : "running", !r ? Theme::gray() : m->paused ? Theme::pink() : Theme::green());
        m_flow->running[i] = r; m_flow->paused[i] = r && m->paused;
    }
}

void GroupTab::addTo(QListWidget *l, const QString &t) {
    l->addItem(QTime::currentTime().toString("hh:mm:ss  ") + t);
    while (l->count() > 200) delete l->takeItem(0);
    l->scrollToBottom();
}
void GroupTab::onMeal(const QString &t) { m_flow->count[0]++; m_flow->pulse[0] = 12; addTo(m_l12, t); }
void GroupTab::onItem(const QString &t) { m_flow->count[1]++; m_flow->pulse[1] = 12; addTo(m_l23, t); }
void GroupTab::onAlert(const QString &t) { m_flow->count[2]++; m_flow->pulse[2] = 12; addTo(m_l31, t); }

void GroupTab::runExperiment() {
    QList<ExpJob> jobs;
    jobs.append({"group_ctl", {"--bench", "40"}, -1, 0});
    auto *d = new ExperimentDialog("Group control: time to pause all workers", "Number of workers (N)", "Time to pause all (ms)",
                                   {"Group signal: one killpg()", "One-by-one: N x kill()"}, jobs,
                                   "N sleeping workers (sigsuspend) are put in one process group. We send SIGSTOP and measure the "
                                   "time until waitpid(WUNTRACED) has seen every worker stopped. Average of 15 runs.", this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->show();
}
