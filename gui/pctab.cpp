#include "pctab.h"
#include "moduleprocess.h"
#include "experimentdialog.h"
#include "theme.h"
#include <QPainter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QProgressBar>
#include <QSplitter>
#include <QTime>
#include <signal.h>

static QString wstate(QChar c, bool prod) {
    switch (c.toLatin1()) {
    case 'W': return prod ? "Producing" : "Consuming";
    case 'T': return "Waiting for turn";
    case 'S': return prod ? "Waiting: buffer full" : "Waiting: buffer empty";
    case 'X': return "In critical section";
    case 'Z': return "Paused (SIGUSR1)";
    case 'D': return "Gone";
    case 'F': return "Finished";
    }
    return "?";
}
static QColor wcolor(QChar c) {
    switch (c.toLatin1()) {
    case 'W': return Theme::green();
    case 'T': return Theme::purple();
    case 'S': return Theme::amber();
    case 'X': return Theme::accent();
    case 'Z': return Theme::pink();
    default:  return Theme::gray();
    }
}

BufferView::BufferView(QWidget *p) : QWidget(p) { setMinimumHeight(190); }

void BufferView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor("#111c33"));
    int n = slots_.size();
    if (!n) { p.setPen(Theme::text()); p.drawText(rect(), Qt::AlignCenter, "Press Start to create the bounded buffer"); return; }
    int perRow = qMin(n, 16), rows = (n + perRow - 1) / perRow;
    double gap = 8, w = qMin(70.0, (width() - 40 - gap * (perRow - 1)) / perRow), h = qMin(60.0, (height() - 70) / rows - gap);
    double x0 = (width() - (perRow * w + (perRow - 1) * gap)) / 2, y0 = 34;
    QFont f = font();
    p.setPen(Theme::muted());
    p.drawText(QRectF(0, 6, width(), 20), Qt::AlignCenter, QString("Bounded buffer: %1 slots (circular)").arg(n));
    for (int k = 0; k < n; k++) {
        int r = k / perRow, c = k % perRow;
        QRectF box(x0 + c * (w + gap), y0 + r * (h + gap), w, h);
        bool full = slots_[k] >= 0;
        if (full) {
            QLinearGradient g(box.topLeft(), box.bottomLeft());
            g.setColorAt(0, QColor("#0ea5e9")); g.setColorAt(1, QColor("#0369a1"));
            p.setBrush(g); p.setPen(QPen(QColor("#7dd3fc"), 1.5));
        } else { p.setBrush(QColor("#0b1222")); p.setPen(QPen(Theme::border(), 1.5, Qt::DashLine)); }
        p.drawRoundedRect(box, 8, 8);
        p.setPen(full ? Qt::white : Theme::gray());
        QFont bf = f; bf.setBold(true); p.setFont(bf);
        p.drawText(box, Qt::AlignCenter, full ? QString("#%1").arg(slots_[k]) : "empty");
        p.setFont(f);
        p.setPen(Theme::muted());
        p.drawText(QRectF(box.left(), box.bottom() + 1, box.width(), 14), Qt::AlignCenter, QString::number(k));
        auto marker = [&](const QString &t, QColor col, bool top) {
            p.setPen(col);
            QFont sf = f; sf.setPointSize(8); sf.setBold(true); p.setFont(sf);
            p.drawText(QRectF(box.left(), top ? box.top() - 16 : box.bottom() + 13, box.width(), 14), Qt::AlignCenter, t);
            p.setFont(f);
        };
        if (k == in) marker("in ▼", Theme::green(), true);
        if (k == out) marker("▲ out", Theme::amber(), false);
    }
    // producers / consumers chips
    double y = height() - 26, x = 12;
    QFont sf = f; sf.setPointSize(8); p.setFont(sf);
    for (int i = 0; i < ps.size(); i++) {
        p.setBrush(wcolor(ps[i])); p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(x, y, 46, 18), 9, 9);
        p.setPen(QColor("#0f172a")); p.drawText(QRectF(x, y, 46, 18), Qt::AlignCenter, QString("P%1 %2").arg(i).arg(ps[i]));
        x += 52;
    }
    x += 20;
    for (int i = 0; i < cs.size(); i++) {
        p.setBrush(wcolor(cs[i])); p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(x, y, 46, 18), 9, 9);
        p.setPen(QColor("#0f172a")); p.drawText(QRectF(x, y, 46, 18), Qt::AlignCenter, QString("C%1 %2").arg(i).arg(cs[i]));
        x += 52;
    }
}

static QLabel *statLabel() { auto *l = new QLabel("-"); l->setProperty("kind", "stat"); l->setAlignment(Qt::AlignCenter); return l; }

PcTab::PcTab(ModuleProcess *mod, QWidget *parent) : QWidget(parent), m_mod(mod) {
    auto *root = new QHBoxLayout(this);
    auto *split = new QSplitter;
    root->addWidget(split);

    auto *left = new QWidget; auto *ll = new QVBoxLayout(left); ll->setContentsMargins(0, 0, 0, 0);
    auto *lvl = new QGroupBox("Buffer level");
    auto *lvll = new QVBoxLayout(lvl);
    m_level = new QProgressBar; m_level->setFormat("%v / %m items");
    m_view = new BufferView;
    lvll->addWidget(m_level); lvll->addWidget(m_view, 1);
    ll->addWidget(lvl, 3);

    auto *cnt = new QGroupBox("Counters");
    auto *cg = new QGridLayout(cnt);
    m_produced = statLabel(); m_consumed = statLabel(); m_tput = statLabel(); m_inbox = statLabel(); m_viol = statLabel(); m_pausedLbl = statLabel();
    QStringList names = {"Produced", "Consumed", "Throughput", "Meal events waiting", "Bound violations", "Producers"};
    QList<QLabel *> labs = {m_produced, m_consumed, m_tput, m_inbox, m_viol, m_pausedLbl};
    for (int i = 0; i < 6; i++) {
        auto *t = new QLabel(names[i]); t->setStyleSheet("color:#94a3b8"); t->setAlignment(Qt::AlignCenter);
        cg->addWidget(t, (i / 3) * 2, i % 3); cg->addWidget(labs[i], (i / 3) * 2 + 1, i % 3);
    }
    ll->addWidget(cnt);

    auto *wk = new QGroupBox("Producers and consumers");
    auto *wl = new QVBoxLayout(wk);
    m_workers = new QTableWidget(0, 3);
    m_workers->setHorizontalHeaderLabels({"Worker", "State", "Items"});
    m_workers->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_workers->verticalHeader()->hide();
    m_workers->setEditTriggers(QAbstractItemView::NoEditTriggers);
    wl->addWidget(m_workers);
    ll->addWidget(wk, 2);
    split->addWidget(left);

    auto *right = new QWidget; auto *rl = new QVBoxLayout(right); rl->setContentsMargins(0, 0, 0, 0);
    auto *setup = new QGroupBox("Setup");
    auto *fl = new QFormLayout(setup);
    m_size = new QSpinBox; m_size->setRange(1, 64); m_size->setValue(8);
    m_np = new QSpinBox; m_np->setRange(1, 8); m_np->setValue(2);
    m_nc = new QSpinBox; m_nc->setRange(1, 8); m_nc->setValue(2);
    m_algo = new QComboBox;
    m_algo->addItem("A: FCFS (first come, first served)", "F");
    m_algo->addItem("B: Round Robin (take turns)", "R");
    m_speed = new QDoubleSpinBox; m_speed->setRange(0.25, 20); m_speed->setValue(1.0); m_speed->setSuffix(" x");
    fl->addRow("Buffer size", m_size);
    fl->addRow("Producers", m_np);
    fl->addRow("Consumers", m_nc);
    fl->addRow("Scheduling", m_algo);
    fl->addRow("Speed", m_speed);
    auto *br = new QHBoxLayout;
    auto *start = new QPushButton("▶ Start / Restart"); start->setProperty("kind", "primary");
    auto *stop = new QPushButton("■ Stop");
    br->addWidget(start); br->addWidget(stop);
    fl->addRow(br);
    rl->addWidget(setup);

    auto *act = new QGroupBox("Actions");
    auto *al = new QVBoxLayout(act);
    m_pause = new QPushButton("⏸ Pause producers (SIGUSR1)"); m_pause->setProperty("kind", "warn");
    auto *graph = new QPushButton("📈 Graph: throughput vs buffer size");
    al->addWidget(m_pause); al->addWidget(graph);
    m_info = new QLabel("Not running"); m_info->setProperty("kind", "stat"); m_info->setWordWrap(true);
    al->addWidget(m_info);
    rl->addWidget(act);

    auto *lg = new QGroupBox("Event log");
    auto *lgl = new QVBoxLayout(lg);
    m_log = new QPlainTextEdit; m_log->setReadOnly(true); m_log->setMaximumBlockCount(600);
    lgl->addWidget(m_log);
    rl->addWidget(lg, 1);
    split->addWidget(right);
    split->setStretchFactor(0, 3); split->setStretchFactor(1, 2);

    connect(start, &QPushButton::clicked, this, &PcTab::startModule);
    connect(stop, &QPushButton::clicked, this, [this] { m_mod->stop(); });
    connect(m_pause, &QPushButton::clicked, this, [this] { m_mod->signalManager(SIGUSR1); });
    connect(graph, &QPushButton::clicked, this, &PcTab::runExperiment);
    connect(m_mod, &ModuleProcess::line, this, &PcTab::onLine);
    connect(m_mod, &ModuleProcess::runningChanged, this, [this](bool r) {
        if (!r) { m_info->setText("Not running"); m_view->slots_.clear(); m_view->update(); }
    });
}

void PcTab::startModule() {
    m_log->clear();
    m_mod->start({"-b", QString::number(m_size->value()), "-p", QString::number(m_np->value()), "-c",
                  QString::number(m_nc->value()), "-a", m_algo->currentData().toString(), "-s", QString::number(m_speed->value())});
}

void PcTab::log(const QString &s, const QString &color) {
    m_log->appendHtml(QString("<span style='color:#64748b'>%1</span> <span style='color:%2'>%3</span>")
                          .arg(QTime::currentTime().toString("hh:mm:ss"), color.isEmpty() ? "#e2e8f0" : color, s.toHtmlEscaped()));
}

void PcTab::onLine(const QString &l) {
    QStringList f = l.split(' ', G3_SKIP_EMPTY);
    if (f.isEmpty()) return;
    const QString &k = f[0];
    if (k == "STATE") {
        QMap<QString, QString> kv;
        for (auto &x : f.mid(1)) { int e = x.indexOf('='); if (e > 0) kv[x.left(e)] = x.mid(e + 1); }
        int count = kv["count"].toInt(), size = kv["size"].toInt();
        m_level->setRange(0, size); m_level->setValue(count);
        m_view->slots_.clear();
        for (auto &x : kv["slots"].split(',')) m_view->slots_ << x.toInt();
        m_view->ps = kv["ps"]; m_view->cs = kv["cs"];
        m_view->in = kv["in"].toInt(); m_view->out = kv["out"].toInt();
        m_view->update();
        m_produced->setText("<b>" + kv["produced"] + "</b>");
        m_consumed->setText("<b>" + kv["consumed"] + "</b>");
        m_tput->setText("<b>" + kv["tput"] + "</b> items/s");
        m_inbox->setText("<b>" + kv["inbox"] + "</b>");
        m_viol->setText(kv["viol"] == "0" ? "<b style='color:#34d399'>0 ✔</b>" : "<b style='color:#f87171'>" + kv["viol"] + "</b>");
        bool paused = kv["paused"] == "1";
        m_pausedLbl->setText(paused ? "<b style='color:#f472b6'>PAUSED</b>" : "<b style='color:#34d399'>running</b>");
        m_pause->setText(paused ? "▶ Resume producers (SIGUSR1)" : "⏸ Pause producers (SIGUSR1)");
        QStringList pc = kv["pc"].split(','), cc = kv["cc"].split(',');
        QString ps = kv["ps"], cs = kv["cs"];
        int rows = ps.size() + cs.size();
        if (m_workers->rowCount() != rows) m_workers->setRowCount(rows);
        auto set = [&](int r, int c, const QString &s, QColor col = QColor()) {
            auto *it = m_workers->item(r, c);
            if (!it) { it = new QTableWidgetItem; m_workers->setItem(r, c, it); }
            it->setText(s); if (col.isValid()) it->setForeground(col);
        };
        for (int i = 0; i < ps.size(); i++) {
            set(i, 0, QString("Producer P%1").arg(i), Theme::accent());
            set(i, 1, wstate(ps[i], true), wcolor(ps[i])); set(i, 2, pc.value(i));
        }
        for (int i = 0; i < cs.size(); i++) {
            int r = ps.size() + i;
            set(r, 0, QString("Consumer C%1").arg(i), Theme::pink());
            set(r, 1, wstate(cs[i], false), wcolor(cs[i])); set(r, 2, cc.value(i));
        }
    } else if (k == "INFO") {
        m_info->setText("Running: " + l.mid(5));
        log("Module started: " + l.mid(5), "#38bdf8");
    } else if (k == "WORKER") {
        log(QString("fork+exec %1 %2, pid %3").arg(f.value(1), f.value(2), f.value(3)), "#94a3b8");
    } else if (k == "ITEM") {
        // ITEM consumer id producer phil meal
        QString src = f.value(4) == "-1" ? "own item" : QString("meal P%1#%2").arg(f.value(4), f.value(5));
        log(QString("C%1 consumed item #%2 from P%3 (%4)").arg(f.value(1), f.value(2), f.value(3), src), "#a5b4fc");
        emit itemEvent(QString("item #%1 by P%2 (%3)").arg(f.value(2), f.value(3), src));
    } else if (k == "EVENT") {
        log(l.mid(6), "#fbbf24");
    } else if (k == "REAPED") {
        log("waitpid reaped " + l.mid(7), "#f472b6");
    } else if (k == "TEST") {
        log(l, "#34d399");
    } else if (k == "STDERR") {
        log(l.mid(7), "#f87171");
    } else if (k == "BYE") {
        log("Module stopped: all workers reaped, FIFO and shared memory removed", "#38bdf8");
    }
}

void PcTab::runExperiment() {
    QList<ExpJob> jobs;
    for (int b : {1, 2, 4, 8, 16, 32, 64})
        for (int a = 0; a < 2; a++) jobs.append({"pc_manager", {"--bench", QString::number(b), a ? "R" : "F", "1"}, a, double(b)});
    auto *d = new ExperimentDialog("Producer-Consumer: throughput", "Buffer size (slots)", "Throughput (items/sec)",
                                   {"A: FCFS", "B: Round Robin"}, jobs,
                                   "3 producer and 3 consumer processes run for 1 s per point with ~2 ms of work per item. "
                                   "Throughput = consumed items / seconds.", this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->show();
}
