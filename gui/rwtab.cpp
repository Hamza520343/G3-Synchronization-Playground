#include "rwtab.h"
#include "moduleprocess.h"
#include "experimentdialog.h"
#include "theme.h"
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QButtonGroup>
#include <QPlainTextEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QSplitter>
#include <QTime>
#include <QTimer>

static QColor labColor(QChar c) {
    switch (c.toLatin1()) {
    case 'R': return Theme::green();
    case 'W': return Theme::amber();
    case 'U': return Theme::purple();
    case 'D': return Theme::gray();
    case 'A': return QColor("#9f1239");
    }
    return Theme::gray();
}
static QString labName(QChar c) {
    switch (c.toLatin1()) {
    case 'R': return "running"; case 'W': return "blocked"; case 'U': return "held back (unsafe)";
    case 'D': return "finished"; case 'A': return "aborted";
    }
    return "-";
}

ResourceGraphView::ResourceGraphView(QWidget *p) : QWidget(p) {
    setMinimumSize(420, 330);
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this] { flash = (flash + 1) % 20; if (!cycle.isEmpty()) update(); });
    t->start(80);
}

static void arrow(QPainter &p, QPointF a, QPointF b, double ra, double rb, QColor c, bool dashed, const QString &label) {
    QPointF d = b - a; double len = std::hypot(d.x(), d.y());
    if (len < 1) return;
    QPointF u = d / len, s = a + u * ra, e = b - u * rb;
    p.setPen(QPen(c, 2.4, dashed ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap));
    p.drawLine(s, e);
    QPointF n(-u.y(), u.x());
    QPolygonF head; head << e << e - u * 12 + n * 6 << e - u * 12 - n * 6;
    p.setPen(Qt::NoPen); p.setBrush(c); p.drawPolygon(head);
    if (!label.isEmpty()) {
        QPointF m = (s + e) / 2 + n * 10;
        p.setPen(c); p.drawText(QRectF(m.x() - 10, m.y() - 8, 20, 16), Qt::AlignCenter, label);
    }
}

void ResourceGraphView::paintEvent(QPaintEvent *) {
    auto pstAt = [&](int i) { return i < pst.size() ? pst[i] : QChar('-'); };
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor("#111c33"));
    if (np == 0) {
        p.setPen(Theme::text());
        p.drawText(rect(), Qt::AlignCenter, "Resource allocation graph\n\nStart a scenario: 'Create circular wait' or 'Random workload'");
        return;
    }
    double topY = 70, botY = height() - 80;
    auto px = [&](int i) { return width() * (i + 1.0) / (np + 1); };
    auto rx = [&](int j) { return width() * (j + 1.0) / (nr + 1); };
    double pr = 24, rs = 26;

    // edges: request P -> R (dashed amber), assignment R -> P (solid green)
    for (int i = 0; i < np; i++) for (int j = 0; j < nr; j++) {
        bool inCycle = cycle.contains(i);
        int a = alloc.value(i).value(j), q = req.value(i).value(j);
        if (a > 0) arrow(p, QPointF(rx(j), botY), QPointF(px(i), topY), rs, pr,
                         inCycle ? Theme::red() : Theme::green(), false, a > 1 ? QString::number(a) : "");
        if (q > 0) arrow(p, QPointF(px(i), topY), QPointF(rx(j), botY), pr, rs,
                         inCycle ? Theme::red() : (pstAt(i) == 'U' ? Theme::purple() : Theme::amber()), true,
                         q > 1 ? QString::number(q) : "");
    }
    QFont f = font(); QFont bf = f; bf.setBold(true);
    // processes
    for (int i = 0; i < np; i++) {
        QPointF c(px(i), topY);
        if (cycle.contains(i)) {
            int alpha = 80 + 170 * qAbs(10 - flash) / 10;
            p.setPen(QPen(QColor(248, 113, 113, alpha), 6)); p.setBrush(Qt::NoBrush);
            p.drawEllipse(c, pr + 6, pr + 6);
        }
        p.setPen(QPen(QColor("#0f172a"), 2)); p.setBrush(labColor(pstAt(i)));
        p.drawEllipse(c, pr, pr);
        p.setFont(bf); p.setPen(QColor("#0f172a"));
        p.drawText(QRectF(c.x() - pr, c.y() - pr, 2 * pr, 2 * pr), Qt::AlignCenter, QString("P%1").arg(i));
        p.setFont(f); p.setPen(Theme::muted());
        p.drawText(QRectF(c.x() - 70, c.y() - pr - 22, 140, 18), Qt::AlignCenter, labName(pstAt(i)));
    }
    // resources with instance dots
    for (int j = 0; j < nr; j++) {
        QRectF box(rx(j) - rs, botY - rs, 2 * rs, 2 * rs);
        p.setPen(QPen(Theme::accent(), 2)); p.setBrush(QColor("#0b1222"));
        p.drawRoundedRect(box, 6, 6);
        int t = total.value(j), av = avail.value(j);
        for (int k = 0; k < t; k++) {
            double dx = box.left() + 2 * rs * (k + 1.0) / (t + 1);
            p.setPen(Qt::NoPen); p.setBrush(k < av ? Theme::accent() : Theme::gray());
            p.drawEllipse(QPointF(dx, box.bottom() - 9), 4, 4);
        }
        p.setFont(bf); p.setPen(Theme::text());
        p.drawText(box.adjusted(0, -8, 0, -8), Qt::AlignCenter, QString("R%1").arg(j));
        p.setFont(f); p.setPen(Theme::muted());
        p.drawText(QRectF(box.left() - 30, box.bottom() + 4, box.width() + 60, 16), Qt::AlignCenter, QString("%1/%2 free").arg(av).arg(t));
    }
    // legend
    double y = height() - 22, x = 10;
    auto leg = [&](QColor c, bool dashed, const QString &t) {
        p.setPen(QPen(c, 2.4, dashed ? Qt::DashLine : Qt::SolidLine)); p.drawLine(QPointF(x, y), QPointF(x + 26, y));
        p.setPen(Theme::text()); p.drawText(QPointF(x + 32, y + 4), t); x += 40 + p.fontMetrics().horizontalAdvance(t);
    };
    leg(Theme::green(), false, "holds (R→P)");
    leg(Theme::amber(), true, "requests (P→R)");
    leg(Theme::purple(), true, "held back by Banker");
    leg(Theme::red(), false, "deadlock cycle");
}

static QLabel *statLabel() { auto *l = new QLabel("-"); l->setProperty("kind", "stat"); l->setAlignment(Qt::AlignCenter); return l; }

RwTab::RwTab(ModuleProcess *mod, QWidget *parent) : QWidget(parent), m_mod(mod) {
    auto *root = new QHBoxLayout(this);
    auto *split = new QSplitter;
    root->addWidget(split);

    // ---------- left: reader-writer ----------
    auto *left = new QWidget; auto *ll = new QVBoxLayout(left); ll->setContentsMargins(0, 0, 0, 0);
    auto *setup = new QGroupBox("Reader-Writer setup");
    auto *sl = new QHBoxLayout(setup);
    m_nr = new QSpinBox; m_nr->setRange(0, 8); m_nr->setValue(3); m_nr->setPrefix("Readers: ");
    m_nw = new QSpinBox; m_nw->setRange(0, 8); m_nw->setValue(2); m_nw->setPrefix("Writers: ");
    m_nrec = new QSpinBox; m_nrec->setRange(1, 8); m_nrec->setValue(4); m_nrec->setPrefix("Records: ");
    auto *start = new QPushButton("▶ Start / Restart"); start->setProperty("kind", "primary");
    auto *stop = new QPushButton("■ Stop");
    sl->addWidget(m_nr); sl->addWidget(m_nw); sl->addWidget(m_nrec); sl->addStretch(); sl->addWidget(start); sl->addWidget(stop);
    ll->addWidget(setup);

    auto *st = new QGroupBox("Live counters");
    auto *sg = new QGridLayout(st);
    m_reading = statLabel(); m_writing = statLabel(); m_active = statLabel(); m_reads = statLabel(); m_writes = statLabel(); m_corrupt = statLabel();
    QStringList names = {"Readers reading now", "Writer", "Active R/W processes", "Reads", "Writes", "Corrupted reads"};
    QList<QLabel *> labs = {m_reading, m_writing, m_active, m_reads, m_writes, m_corrupt};
    for (int i = 0; i < 6; i++) {
        auto *t = new QLabel(names[i]); t->setStyleSheet("color:#94a3b8"); t->setAlignment(Qt::AlignCenter);
        sg->addWidget(t, (i / 3) * 2, i % 3); sg->addWidget(labs[i], (i / 3) * 2 + 1, i % 3);
    }
    ll->addWidget(st);

    auto *wk = new QGroupBox("Readers and writers");
    auto *wl = new QVBoxLayout(wk);
    m_workers = new QTableWidget(0, 5);
    m_workers->setHorizontalHeaderLabels({"Slot", "PID", "Role", "State", "Ops / record"});
    m_workers->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_workers->verticalHeader()->hide();
    m_workers->setEditTriggers(QAbstractItemView::NoEditTriggers);
    wl->addWidget(m_workers);
    ll->addWidget(wk, 2);

    auto *rc = new QGroupBox("Shared record store (items from Member 2)");
    auto *rcl = new QVBoxLayout(rc);
    m_records = new QTableWidget(0, 5);
    m_records->setHorizontalHeaderLabels({"Record", "Item", "Producer", "Meal (phil#meal)", "Version"});
    m_records->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_records->verticalHeader()->hide();
    m_records->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rcl->addWidget(m_records);
    ll->addWidget(rc, 1);
    m_info = new QLabel("Not running"); m_info->setProperty("kind", "stat"); m_info->setWordWrap(true);
    ll->addWidget(m_info);
    split->addWidget(left);

    // ---------- right: deadlock lab ----------
    auto *right = new QWidget; auto *rl = new QVBoxLayout(right); rl->setContentsMargins(0, 0, 0, 0);
    auto *lab = new QGroupBox("Deadlock Lab");
    auto *labl = new QVBoxLayout(lab);
    auto *alg = new QHBoxLayout;
    m_modeW = new QRadioButton("A: Wait-for graph detection"); m_modeW->setChecked(true);
    m_modeB = new QRadioButton("B: Banker's avoidance");
    auto *grp = new QButtonGroup(this); grp->addButton(m_modeW); grp->addButton(m_modeB);
    alg->addWidget(new QLabel("<b>Algorithm:</b>")); alg->addWidget(m_modeW); alg->addWidget(m_modeB); alg->addStretch();
    labl->addLayout(alg);
    auto *btns = new QHBoxLayout;
    auto *circ = new QPushButton("⟳ Create circular wait (3 processes)"); circ->setProperty("kind", "danger");
    auto *rnd = new QPushButton("🎲 Random workload (5 processes)");
    auto *clr = new QPushButton("Clear");
    btns->addWidget(circ); btns->addWidget(rnd); btns->addWidget(clr);
    labl->addLayout(btns);
    m_banner = new QLabel("No deadlock");
    m_banner->setProperty("kind", "banner-green");
    labl->addWidget(m_banner);
    m_graph = new ResourceGraphView;
    labl->addWidget(m_graph, 1);
    m_labInfo = new QLabel("-"); m_labInfo->setProperty("kind", "stat"); m_labInfo->setWordWrap(true); m_labInfo->setTextFormat(Qt::RichText);
    m_checkInfo = new QLabel("-"); m_checkInfo->setProperty("kind", "stat"); m_checkInfo->setWordWrap(true); m_checkInfo->setTextFormat(Qt::RichText);
    labl->addWidget(m_labInfo); labl->addWidget(m_checkInfo);
    auto *graph = new QPushButton("📈 Graph: detection / decision time vs size");
    labl->addWidget(graph);
    rl->addWidget(lab, 3);

    auto *lg = new QGroupBox("Log (logger thread → /tmp/g3_rw.log)");
    auto *lgl = new QVBoxLayout(lg);
    m_log = new QPlainTextEdit; m_log->setReadOnly(true); m_log->setMaximumBlockCount(800);
    lgl->addWidget(m_log);
    rl->addWidget(lg, 1);
    split->addWidget(right);
    split->setStretchFactor(0, 1); split->setStretchFactor(1, 1);

    connect(start, &QPushButton::clicked, this, &RwTab::startModule);
    connect(stop, &QPushButton::clicked, this, [this] { m_mod->stop(); });
    connect(m_modeW, &QRadioButton::toggled, this, [this](bool on) { m_mod->send(on ? "mode W" : "mode B"); });
    connect(circ, &QPushButton::clicked, this, [this] { m_mod->send("lab circular"); });
    connect(rnd, &QPushButton::clicked, this, [this] { m_mod->send("lab random"); });
    connect(clr, &QPushButton::clicked, this, [this] { m_mod->send("lab clear"); });
    connect(graph, &QPushButton::clicked, this, &RwTab::runExperiment);
    connect(m_mod, &ModuleProcess::line, this, &RwTab::onLine);
    connect(m_mod, &ModuleProcess::runningChanged, this, [this](bool r) {
        if (!r) { m_info->setText("Not running"); m_graph->np = 0; m_graph->update(); }
    });
}

void RwTab::startModule() {
    m_log->clear();
    m_mod->start({"-r", QString::number(m_nr->value()), "-w", QString::number(m_nw->value()),
                  "-k", QString::number(m_nrec->value()), "-m", m_modeB->isChecked() ? "B" : "W"});
}

void RwTab::log(const QString &s, const QString &color) {
    m_log->appendHtml(QString("<span style='color:#64748b'>%1</span> <span style='color:%2'>%3</span>")
                          .arg(QTime::currentTime().toString("hh:mm:ss"), color.isEmpty() ? "#e2e8f0" : color, s.toHtmlEscaped()));
}

void RwTab::setBanner(const QString &text, const QString &kind) {
    m_banner->setText(text);
    m_banner->setProperty("kind", kind);
    m_banner->style()->polish(m_banner);
}

static QMap<QString, QString> kvs(const QStringList &f) {
    QMap<QString, QString> kv;
    for (auto &x : f) { int e = x.indexOf('='); if (e > 0) kv[x.left(e)] = x.mid(e + 1); }
    return kv;
}
static QVector<QVector<int>> matrix(const QString &s) {
    QVector<QVector<int>> m;
    if (s == "-") return m;
    for (auto &row : s.split('/')) { QVector<int> r; for (auto &v : row.split(',')) r << v.toInt(); m << r; }
    return m;
}

void RwTab::onLine(const QString &l) {
    QStringList f = l.split(' ', G3_SKIP_EMPTY);
    if (f.isEmpty()) return;
    const QString &k = f[0];
    auto setCell = [](QTableWidget *t, int r, int c, const QString &s, QColor col = QColor()) {
        auto *it = t->item(r, c);
        if (!it) { it = new QTableWidgetItem; t->setItem(r, c, it); }
        it->setText(s); if (col.isValid()) it->setForeground(col);
    };
    if (k == "STATE") {
        auto kv = kvs(f.mid(1));
        m_reading->setText(QString("<b>%1</b>").arg(kv["reading"]));
        m_writing->setText(kv["writing"] == "1" ? "<b style='color:#f472b6'>WRITING</b>" : "<b style='color:#94a3b8'>idle</b>");
        m_active->setText("<b>" + kv["active"] + "</b>");
        m_reads->setText("<b>" + kv["reads"] + "</b>");
        m_writes->setText("<b>" + kv["writes"] + "</b>");
        m_corrupt->setText(kv["corrupt"] == "0" ? "<b style='color:#34d399'>0 ✔</b>" : "<b style='color:#f87171'>" + kv["corrupt"] + "</b>");
    } else if (k == "WORKERS") {
        QStringList ws = l.mid(8).split(';', G3_SKIP_EMPTY);
        m_workers->setRowCount(ws.size());
        for (int i = 0; i < ws.size(); i++) {
            QStringList w = ws[i].split(':');           // slot pid role state ops rec
            bool reader = w.value(2) == "R";
            QChar s = w.value(3).isEmpty() ? QChar('F') : w.value(3)[0];
            QString sn; QColor sc;
            switch (s.toLatin1()) {
            case 'I': sn = "idle"; sc = Theme::muted(); break;
            case 'Q': sn = "waiting"; sc = Theme::amber(); break;
            case 'R': sn = "READING"; sc = Theme::green(); break;
            case 'X': sn = "WRITING"; sc = Theme::pink(); break;
            default:  sn = "finished"; sc = Theme::gray();
            }
            setCell(m_workers, i, 0, w.value(0));
            setCell(m_workers, i, 1, w.value(1));
            setCell(m_workers, i, 2, reader ? "Reader" : "Writer", reader ? Theme::accent() : Theme::pink());
            setCell(m_workers, i, 3, sn, sc);
            setCell(m_workers, i, 4, QString("%1 ops, rec %2").arg(w.value(4), w.value(5) == "-1" ? "-" : w.value(5)));
        }
    } else if (k == "RECS") {
        QStringList rs = l.mid(5).split(';', G3_SKIP_EMPTY);
        m_records->setRowCount(rs.size());
        for (int i = 0; i < rs.size(); i++) {
            QStringList r = rs[i].split(':');           // idx item producer phil meal version
            bool empty = r.value(5) == "0";
            setCell(m_records, i, 0, "R" + r.value(0));
            setCell(m_records, i, 1, empty ? "-" : (r.value(1) == "-1" ? "local" : "#" + r.value(1)));
            setCell(m_records, i, 2, empty || r.value(2) == "-1" ? "-" : "P" + r.value(2));
            setCell(m_records, i, 3, empty || r.value(3) == "-1" ? "-" : QString("phil %1 #%2").arg(r.value(3), r.value(4)));
            setCell(m_records, i, 4, "v" + r.value(5));
        }
    } else if (k == "LAB") {
        auto kv = kvs(f.mid(1));
        m_graph->np = kv["np"].toInt(); m_graph->nr = kv["nr"].toInt();
        m_graph->total.clear(); m_graph->avail.clear();
        if (kv["total"] != "-") for (auto &v : kv["total"].split(',')) m_graph->total << v.toInt();
        if (kv["avail"] != "-") for (auto &v : kv["avail"].split(',')) m_graph->avail << v.toInt();
        m_graph->alloc = matrix(kv["alloc"]); m_graph->req = matrix(kv["req"]);
        m_graph->pst = kv["ps"] == "-" ? "" : kv["ps"];
        m_graph->update();
        bool w = kv["mode"] == "W";
        if (w != m_modeW->isChecked()) { QSignalBlocker b1(m_modeW), b2(m_modeB); m_modeW->setChecked(w); m_modeB->setChecked(!w); }
        m_labInfo->setText(QString("Mode: <b>%1</b> &nbsp; Available: <b>[%2]</b> &nbsp; Max claim: <b>%3</b><br>"
                                   "Requests granted: <b>%4</b> &nbsp; Requests held back as unsafe: <b>%5</b>")
                               .arg(w ? "A: wait-for graph detection" : "B: Banker's avoidance", kv["avail"], kv["max"],
                                    kv["granted"], kv["unsafe"]));
        if (m_graph->np == 0 && !m_inDeadlock) setBanner("No deadlock lab running", "banner-green");
    } else if (k == "CHECK") {
        auto kv = kvs(f.mid(1));
        QString cyc = kv["cycle"];
        m_graph->cycle.clear();
        if (cyc != "-") for (auto &v : cyc.split(',')) m_graph->cycle << v.toInt();
        QString seq = kv["seq"] == "-" ? "none" : "P" + kv["seq"].replace(",", " → P");
        QString edges = kv["edges"] == "-" ? "none" : kv["edges"].replace(">", "→P").replace(",", ", P").prepend("P");
        m_checkInfo->setText(QString("Checker: wait-for edges <b>%1</b><br>Banker: state is <b>%2</b>, safe sequence <b>%3</b><br>"
                                     "Detection time <b>%4 µs</b> &nbsp; Banker decision time <b>%5 µs</b>")
                                 .arg(edges, kv["safe"] == "1" ? "<span style='color:#34d399'>SAFE</span>" : "<span style='color:#f87171'>UNSAFE</span>",
                                      seq, kv["wfg_us"], kv["banker_us"]));
        if (!m_inDeadlock && m_graph->np > 0) {
            bool held = m_graph->pst.contains('U');
            if (kv["mode"] == "B") setBanner(held ? "🛡 Banker held back an unsafe request: deadlock avoided" : "✔ Banker: system is in a safe state", "banner-green");
            else setBanner("✔ No cycle in the wait-for graph", "banner-green");
        }
    } else if (k == "DEADLOCK") {
        if (f.value(1) == "cycle") {
            m_inDeadlock = true;
            QString c = "P" + f.value(2).replace(",", " → P");
            setBanner(QString("⛔ DEADLOCK DETECTED: %1 → P%2  (alert sent to Member 1)").arg(c, f.value(2).section(',', 0, 0)), "banner-red");
            log("DEADLOCK cycle " + c, "#f87171");
        } else { m_inDeadlock = false; setBanner("✔ Deadlock resolved", "banner-green"); }
    } else if (k == "RECOVER") {
        log("Recovery: " + l.mid(8), "#fbbf24");
    } else if (k == "LOG") {
        QString t = l.mid(4);
        log(t, t.contains("DEADLOCK") ? "#f87171" : t.contains("reaped") ? "#f472b6" : t.contains("lab") ? "#a78bfa" : "#cbd5e1");
    } else if (k == "INFO") {
        m_info->setText("Running: " + l.mid(5));
        log("Module started: " + l.mid(5), "#38bdf8");
    } else if (k == "STDERR") {
        log(l.mid(7), "#f87171");
    } else if (k == "BYE") {
        log("Module stopped: all children reaped, FIFO and shared memory removed", "#38bdf8");
    }
}

void RwTab::runExperiment() {
    QList<ExpJob> jobs;
    jobs.append({"checker", {"--bench", "200"}, -1, 0});
    auto *d = new ExperimentDialog("Deadlock: time to detect or decide", "Number of processes = resources (n)", "Time (ms)",
                                   {"A: wait-for graph cycle detection", "B: Banker's safety check"}, jobs,
                                   "For each n the checker builds random states with n processes and n resources and times one "
                                   "cycle detection (DFS, O(n²)) and one Banker's safety check (worst case O(n³)). Average of many runs.", this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->show();
}
