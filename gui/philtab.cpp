#include "philtab.h"
#include "moduleprocess.h"
#include "experimentdialog.h"
#include "theme.h"
#include <QPainter>
#include <QtMath>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QSplitter>
#include <QTime>
#include <QTimer>

static QColor stateColor(QChar s) {
    switch (s.toLatin1()) {
    case 'T': return Theme::blue();
    case 'H': return Theme::amber();
    case 'E': return Theme::green();
    default:  return Theme::gray();
    }
}
static QString stateName(QChar s) {
    switch (s.toLatin1()) { case 'T': return "Thinking"; case 'H': return "Waiting (hungry)"; case 'E': return "Eating"; default: return "Gone"; }
}

PhilTableView::PhilTableView(QWidget *p) : QWidget(p) {
    setMinimumSize(460, 460);
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this] { flash = (flash + 1) % 20; update(); });
    t->start(80);
}

void PhilTableView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor("#111c33"));
    int n = states.size();
    QPointF c(width() / 2.0, height() / 2.0 - 10);
    double R = qMin(width(), height() - 60) / 2.0 - 60;
    if (R < 60) R = 60;

    // table
    QRadialGradient g(c, R * 0.75);
    g.setColorAt(0, QColor("#3b2f24")); g.setColorAt(1, QColor("#21180f"));
    p.setPen(QPen(QColor("#5b4636"), 3)); p.setBrush(g);
    p.drawEllipse(c, R * 0.68, R * 0.68);
    p.setPen(Theme::muted());
    QFont f = font(); f.setPointSize(9); p.setFont(f);
    if (n == 0) { p.setPen(Theme::text()); p.drawText(rect(), Qt::AlignCenter, "Press Start to seat the philosophers"); return; }

    // bowl in the middle
    p.setPen(Qt::NoPen); p.setBrush(QColor("#c2410c"));
    p.drawEllipse(c, R * 0.16, R * 0.16);
    p.setBrush(QColor("#fdba74")); p.drawEllipse(c, R * 0.11, R * 0.11);

    double pr = qMax(18.0, qMin(42.0, R * 2.6 / n));      // philosopher radius
    auto ang = [&](double i) { return -M_PI / 2 + i * 2 * M_PI / n; };

    // forks: fork i lies between philosopher i and i+1 (its left fork); drawn near its holder
    for (int i = 0; i < n && i < forks.size(); i++) {
        double a = ang(i + 0.5), rr = R * 0.52;
        int owner = forks[i];
        QColor col = QColor("#cbd5e1");
        if (owner >= 0 && owner < n) {
            double oa = ang(owner);
            // move the fork towards its owner
            double da = std::remainder(oa - a, 2 * M_PI);
            a += da * 0.55; rr = R * 0.62;
            col = Theme::series(owner);
        }
        QPointF fc(c.x() + rr * cos(a), c.y() + rr * sin(a));
        p.save();
        p.translate(fc); p.rotate(qRadiansToDegrees(a) + 90);
        p.setPen(QPen(col, 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(0, -16), QPointF(0, 12));
        p.setPen(QPen(col, 2, Qt::SolidLine, Qt::RoundCap));
        for (int k = -1; k <= 1; k++) p.drawLine(QPointF(k * 4, -16), QPointF(k * 4, -24));
        p.restore();
        p.setPen(Theme::muted());
        QPointF lp(c.x() + R * 0.40 * cos(ang(i + 0.5)), c.y() + R * 0.40 * sin(ang(i + 0.5)));
        p.drawText(QRectF(lp.x() - 14, lp.y() - 8, 28, 16), Qt::AlignCenter, QString("F%1").arg(i));
    }

    // philosophers
    for (int i = 0; i < n; i++) {
        double a = ang(i);
        QPointF pc(c.x() + (R + pr * 0.3) * cos(a), c.y() + (R + pr * 0.3) * sin(a));
        QColor col = stateColor(states[i]);
        bool starve = starving.contains(i);
        if (states[i] == 'E') {                   // glow while eating
            QRadialGradient gl(pc, pr * 1.6);
            gl.setColorAt(0, QColor(52, 211, 153, 120)); gl.setColorAt(1, QColor(52, 211, 153, 0));
            p.setPen(Qt::NoPen); p.setBrush(gl); p.drawEllipse(pc, pr * 1.6, pr * 1.6);
        }
        if (starve || deadlock) {
            int alpha = 80 + 170 * qAbs(10 - flash) / 10;
            p.setPen(QPen(QColor(248, 113, 113, alpha), 5)); p.setBrush(Qt::NoBrush);
            p.drawEllipse(pc, pr + 7, pr + 7);
        }
        p.setPen(QPen(Theme::series(i), 3));
        p.setBrush(col);
        p.drawEllipse(pc, pr, pr);
        p.setPen(QColor("#0f172a"));
        QFont bf = font(); bf.setBold(true); bf.setPointSizeF(qMax(8.0, pr / 3.2)); p.setFont(bf);
        p.drawText(QRectF(pc.x() - pr, pc.y() - pr, 2 * pr, 2 * pr), Qt::AlignCenter,
                   states[i] == 'D' ? "✕" : QString("P%1").arg(i));
        p.setFont(f);
        p.setPen(Theme::text());
        double off = R + pr * 1.55 + 10 + 34 * qAbs(cos(a));
        QPointF lp(c.x() + off * cos(a), c.y() + off * sin(a));
        int m = i < meals.size() ? meals[i] : 0;
        p.drawText(QRectF(lp.x() - 50, lp.y() - 9, 100, 18), Qt::AlignCenter, QString("%1 meal%2").arg(m).arg(m == 1 ? "" : "s"));
    }

    // legend
    struct { const char *t; QColor c; } L[] = { {"Thinking", Theme::blue()}, {"Waiting", Theme::amber()},
                                               {"Eating", Theme::green()}, {"Gone", Theme::gray()}, {"Starving", Theme::red()} };
    double x = 14, y = height() - 24;
    for (auto &l : L) {
        p.setPen(Qt::NoPen); p.setBrush(l.c); p.drawEllipse(QPointF(x + 6, y + 6), 6, 6);
        p.setPen(Theme::text()); p.drawText(QPointF(x + 16, y + 11), l.t);
        x += 92;
    }
}

PhilTab::PhilTab(ModuleProcess *mod, QWidget *parent) : QWidget(parent), m_mod(mod) {
    auto *root = new QHBoxLayout(this);
    auto *split = new QSplitter;
    root->addWidget(split);

    auto *left = new QWidget; auto *ll = new QVBoxLayout(left); ll->setContentsMargins(0, 0, 0, 0);
    m_banner = new QLabel("No deadlock, no starvation");
    m_banner->setProperty("kind", "banner-green");
    m_view = new PhilTableView;
    ll->addWidget(m_banner);
    ll->addWidget(m_view, 1);
    split->addWidget(left);

    auto *right = new QWidget; auto *rl = new QVBoxLayout(right); rl->setContentsMargins(0, 0, 0, 0);
    auto *setup = new QGroupBox("Setup");
    auto *fl = new QFormLayout(setup);
    m_n = new QSpinBox; m_n->setRange(2, 16); m_n->setValue(5);
    m_algo = new QComboBox;
    m_algo->addItem("A: Resource ordering (lower fork first)", "A");
    m_algo->addItem("B: Waiter / N-1 seat limit", "B");
    m_algo->addItem("Naive left-then-right (deadlock demo)", "N");
    m_speed = new QDoubleSpinBox; m_speed->setRange(0.25, 10); m_speed->setValue(1.0); m_speed->setSuffix(" x");
    fl->addRow("Philosophers (N)", m_n);
    fl->addRow("Algorithm", m_algo);
    fl->addRow("Speed", m_speed);
    auto *br = new QHBoxLayout;
    m_start = new QPushButton("▶ Start / Restart"); m_start->setProperty("kind", "primary");
    m_stop = new QPushButton("■ Stop");
    br->addWidget(m_start); br->addWidget(m_stop);
    fl->addRow(br);
    rl->addWidget(setup);

    auto *act = new QGroupBox("Actions");
    auto *al = new QGridLayout(act);
    auto *reset = new QPushButton("Reset forks"); reset->setProperty("kind", "warn");
    m_killId = new QSpinBox; m_killId->setRange(0, 15); m_killId->setPrefix("P");
    auto *kill = new QPushButton("kill -9"); kill->setProperty("kind", "danger");
    auto *graph = new QPushButton("📈 Graph: waiting time vs N");
    al->addWidget(reset, 0, 0, 1, 3);
    al->addWidget(new QLabel("Philosopher"), 1, 0); al->addWidget(m_killId, 1, 1); al->addWidget(kill, 1, 2);
    al->addWidget(graph, 2, 0, 1, 3);
    rl->addWidget(act);

    auto *stats = new QGroupBox("Statistics");
    auto *sl = new QVBoxLayout(stats);
    m_info = new QLabel("Not running"); m_info->setProperty("kind", "stat"); m_info->setWordWrap(true);
    m_totals = new QLabel(""); m_totals->setProperty("kind", "stat");
    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({"Philosopher", "State", "Meals", "Avg wait"});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    sl->addWidget(m_info); sl->addWidget(m_totals); sl->addWidget(m_table, 1);
    rl->addWidget(stats, 1);

    auto *lg = new QGroupBox("Event log");
    auto *lgl = new QVBoxLayout(lg);
    m_log = new QPlainTextEdit; m_log->setReadOnly(true); m_log->setMaximumBlockCount(600);
    lgl->addWidget(m_log);
    rl->addWidget(lg, 1);
    split->addWidget(right);
    split->setStretchFactor(0, 3); split->setStretchFactor(1, 2);

    connect(m_start, &QPushButton::clicked, this, &PhilTab::startModule);
    connect(m_stop, &QPushButton::clicked, this, [this] { m_mod->stop(); });
    connect(reset, &QPushButton::clicked, this, [this] { m_mod->send("reset"); });
    connect(kill, &QPushButton::clicked, this, [this] { m_mod->send(QString("kill %1").arg(m_killId->value())); });
    connect(graph, &QPushButton::clicked, this, &PhilTab::runExperiment);
    connect(m_mod, &ModuleProcess::line, this, &PhilTab::onLine);
    connect(m_mod, &ModuleProcess::runningChanged, this, [this](bool r) {
        if (!r) { m_info->setText("Not running"); m_view->states.clear(); m_view->update(); }
    });
}

void PhilTab::startModule() {
    m_log->clear();
    m_view->starving.clear(); m_view->deadlock = false;
    m_mod->start({"-n", QString::number(m_n->value()), "-a", m_algo->currentData().toString(),
                  "-s", QString::number(m_speed->value())});
    m_killId->setMaximum(m_n->value() - 1);
}

void PhilTab::log(const QString &s, const QString &color) {
    QString t = QTime::currentTime().toString("hh:mm:ss");
    m_log->appendHtml(QString("<span style='color:#64748b'>%1</span> <span style='color:%2'>%3</span>")
                          .arg(t, color.isEmpty() ? "#e2e8f0" : color, s.toHtmlEscaped()));
}

void PhilTab::onLine(const QString &l) {
    QStringList f = l.split(' ', G3_SKIP_EMPTY);
    if (f.isEmpty()) return;
    const QString &k = f[0];
    if (k == "STATE" && f.size() >= 5) {
        m_view->states = f[1];
        m_view->forks.clear(); m_view->meals.clear();
        for (auto &x : f[2].split(',')) m_view->forks << x.toInt();
        for (auto &x : f[3].split(',')) m_view->meals << x.toInt();
        QStringList w = f[4].split(',');
        int n = f[1].size(), total = 0;
        double wsum = 0; int wn = 0;
        if (m_table->rowCount() != n) m_table->setRowCount(n);
        for (int i = 0; i < n; i++) {
            auto set = [&](int c, const QString &s, QColor col = QColor()) {
                auto *it = m_table->item(i, c);
                if (!it) { it = new QTableWidgetItem; m_table->setItem(i, c, it); }
                it->setText(s);
                if (col.isValid()) it->setForeground(col);
            };
            set(0, QString("P%1").arg(i), Theme::series(i));
            set(1, stateName(f[1][i]), stateColor(f[1][i]));
            set(2, QString::number(m_view->meals.value(i)));
            set(3, w.value(i) + " ms");
            total += m_view->meals.value(i);
            if (m_view->meals.value(i)) { wsum += w.value(i).toDouble() * m_view->meals.value(i); wn += m_view->meals.value(i); }
        }
        m_totals->setText(QString("Total meals: <b>%1</b> &nbsp;&nbsp; Average waiting time: <b>%2 ms</b>")
                              .arg(total).arg(wn ? wsum / wn : 0, 0, 'f', 0));
        m_view->update();
    } else if (k == "INFO") {
        m_info->setText("Running: " + l.mid(5).replace("algo=A", "algo=A (resource ordering)")
                                          .replace("algo=B", "algo=B (waiter, N-1 seats)").replace("algo=N", "algo=naive"));
        log("Module started: " + l.mid(5), "#38bdf8");
    } else if (k == "WORKER") {
        log(QString("fork+exec phil_worker P%1, pid %2").arg(f.value(1), f.value(2)), "#94a3b8");
    } else if (k == "MEAL") {
        emit mealEvent(QString("P%1 meal #%2").arg(f.value(1), f.value(2)));
    } else if (k == "STARVE") {
        m_view->starving.clear();
        if (f.value(1) != "-") for (auto &x : f.value(1).split(',')) m_view->starving << x.toInt();
        if (!m_view->deadlock) {
            if (m_view->starving.isEmpty()) { m_banner->setText("✔ No deadlock, no starvation"); m_banner->setProperty("kind", "banner-green"); }
            else { m_banner->setText("⚠ Starving (hungry > 4 s): P" + f.value(1).replace(",", ", P")); m_banner->setProperty("kind", "banner-amber"); }
            m_banner->style()->polish(m_banner);
        }
    } else if (k == "SNAP") {
        if (f.value(1).contains('E') && m_view->deadlock) {     // someone eats again: deadlock is over
            m_view->deadlock = false;
            m_banner->setText("✔ Deadlock cleared, philosophers are eating again");
            m_banner->setProperty("kind", "banner-green"); m_banner->style()->polish(m_banner);
        }
    } else if (k == "DEADLOCK") {
        m_view->deadlock = true;
        m_banner->setText("⛔ DEADLOCK: every philosopher holds one fork and waits for the next. Press Reset forks.");
        m_banner->setProperty("kind", "banner-red"); m_banner->style()->polish(m_banner);
        log(l.mid(9), "#f87171");
    } else if (k == "ALERT") {
        m_alerts++;
        log("Deadlock alert from Member 3 (FIFO g3_m3_m1):" + l.mid(5), "#f87171");
        emit alertEvent("ALERT" + l.mid(5));
    } else if (k == "EDGE") {
        log("  wait-for edge" + l.mid(4), "#fca5a5");
        emit alertEvent("EDGE" + l.mid(4));
    } else if (k == "EVENT") {
        log(l.mid(6), "#fbbf24");
        if (l.contains("forks reset")) { m_view->deadlock = false; }
    } else if (k == "REAPED") {
        log(QString("waitpid reaped P%1 (pid %2, %3 %4) - forks released").arg(f.value(1), f.value(2), f.value(3), f.value(4)), "#f472b6");
    } else if (k == "STDERR") {
        log(l.mid(7), "#f87171");
    } else if (k == "BYE") {
        log("Module stopped: all workers reaped, FIFO and shared memory removed", "#38bdf8");
    }
}

void PhilTab::runExperiment() {
    QList<ExpJob> jobs;
    for (int n = 2; n <= 12; n++)
        for (int a = 0; a < 2; a++) jobs.append({"phil_manager", {"--bench", QString::number(n), a ? "B" : "A", "1.5"}, a, double(n)});
    auto *d = new ExperimentDialog("Dining Philosophers: average waiting time", "Number of philosophers (N)",
                                   "Average waiting time (ms)", {"A: resource ordering", "B: waiter (N-1 seats)"}, jobs,
                                   "Each point runs N philosopher processes for 1.5 s with short think/eat times "
                                   "and measures the average time from 'hungry' to 'eating'.", this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->show();
}
