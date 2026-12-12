// Synchronization Playground - Qt front end.
// Ctrl+C in the terminal: SIGINT is caught (self-pipe trick) and every module is shut down cleanly.
#include "mainwindow.h"
#include "theme.h"
#include <QApplication>
#include <QSocketNotifier>
#include <QPalette>
#include <QTimer>
#include <sys/socket.h>
#include <signal.h>
#include <unistd.h>

static int sigfd[2];
static void on_signal(int s) { char c = (char)s; if (write(sigfd[0], &c, 1) < 0) {} }

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Synchronization Playground");
    app.setStyle("Fusion");
    QPalette pal;
    pal.setColor(QPalette::Window, Theme::bg());
    pal.setColor(QPalette::WindowText, Theme::text());
    pal.setColor(QPalette::Base, QColor("#0b1222"));
    pal.setColor(QPalette::AlternateBase, Theme::card());
    pal.setColor(QPalette::Text, Theme::text());
    pal.setColor(QPalette::Button, Theme::card2());
    pal.setColor(QPalette::ButtonText, Theme::text());
    pal.setColor(QPalette::Highlight, QColor("#0369a1"));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    app.setPalette(pal);
    app.setStyleSheet(Theme::styleSheet());

    MainWindow w;

    socketpair(AF_UNIX, SOCK_STREAM, 0, sigfd);
    struct sigaction sa = {};
    sa.sa_handler = on_signal; sigemptyset(&sa.sa_mask); sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
    QSocketNotifier sn(sigfd[1], QSocketNotifier::Read);
    QObject::connect(&sn, &QSocketNotifier::activated, [&] {
        char c; if (read(sigfd[1], &c, 1) < 0) {}
        fprintf(stderr, "\nSignal %d received: stopping all modules, reaping children, removing FIFOs...\n", c);
        w.shutdownAll();
        fprintf(stderr, "Clean shutdown done.\n");
        app.quit();
    });

    // optional: --autostart  --tab N  --screenshot file.png --after ms  (used for demos and tests)
    QStringList args = app.arguments();
    if (args.contains("--autostart")) QTimer::singleShot(300, &w, [&] { w.startAll(); });
    int ti = args.indexOf("--tab");
    if (ti > 0 && ti + 1 < args.size()) w.showTab(args[ti + 1].toInt());
    int ei = args.indexOf("--experiment");
    if (ei > 0 && ei + 1 < args.size()) QTimer::singleShot(500, &w, [&w, args, ei] { w.experiment(args[ei + 1].toInt()); });
    int si = args.indexOf("--screenshot");
    if (si > 0 && si + 1 < args.size()) {
        int ai = args.indexOf("--after");
        int after = (ai > 0 && ai + 1 < args.size()) ? args[ai + 1].toInt() : 5000;
        QString file = args[si + 1];
        QTimer::singleShot(after, &w, [&w, file, &app] {
            QWidget *target = &w;                       // grab an open experiment window if there is one
            for (QWidget *tw : QApplication::topLevelWidgets()) if (tw != &w && tw->isVisible() && tw->inherits("QDialog")) target = tw;
            target->grab().save(file); w.shutdownAll(); app.quit(); });
    }
    for (int i = 0; i + 1 < args.size(); i++) if (args[i] == "--send") {   // --send module:command:delay_ms
        QStringList p = args[i + 1].split(':');
        if (p.size() == 3) QTimer::singleShot(p[2].toInt(), &w, [&w, p] { w.sendTo(p[0].toInt(), p[1]); });
    }
    w.show();
    int r = app.exec();
    w.shutdownAll();
    return r;
}
