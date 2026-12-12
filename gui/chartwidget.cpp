#include "chartwidget.h"
#include "theme.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <cmath>

ChartWidget::ChartWidget(QWidget *parent) : QWidget(parent) {
    setMinimumSize(520, 340);
    setMouseTracking(true);
}
void ChartWidget::setTitles(const QString &t, const QString &x, const QString &y) { m_title = t; m_x = x; m_y = y; update(); }
void ChartWidget::setSeriesNames(const QStringList &n) { m_names = n; m_data.resize(n.size()); update(); }
void ChartWidget::addPoint(int s, double x, double y) {
    if (s >= m_data.size()) m_data.resize(s + 1);
    m_data[s].append(QPointF(x, y));
    std::sort(m_data[s].begin(), m_data[s].end(), [](auto a, auto b) { return a.x() < b.x(); });
    update();
}
void ChartWidget::clear() { for (auto &s : m_data) s.clear(); update(); }
void ChartWidget::mouseMoveEvent(QMouseEvent *e) { m_mouse = e->pos(); update(); }
void ChartWidget::leaveEvent(QEvent *) { m_mouse = {-1, -1}; update(); }

static double niceStep(double range, int ticks) {
    double raw = range / ticks, mag = std::pow(10, std::floor(std::log10(raw))), r = raw / mag;
    return (r < 1.5 ? 1 : r < 3 ? 2 : r < 7 ? 5 : 10) * mag;
}

void ChartWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Theme::card());
    QRectF plot(70, 50, width() - 100, height() - 110);

    p.setPen(Theme::text());
    QFont f = font(); f.setPointSizeF(12); f.setBold(true); p.setFont(f);
    p.drawText(QRectF(0, 10, width(), 28), Qt::AlignCenter, m_title);
    f.setPointSizeF(9); f.setBold(false); p.setFont(f);

    double xmin = 1e300, xmax = -1e300, ymin = 0, ymax = -1e300;
    for (auto &s : m_data) for (auto &pt : s) {
        xmin = std::min(xmin, pt.x()); xmax = std::max(xmax, pt.x()); ymax = std::max(ymax, pt.y());
    }
    if (xmin > xmax) { xmin = 0; xmax = 10; ymax = 1; }
    if (xmax == xmin) xmax = xmin + 1;
    if (ymax <= 0) ymax = 1;
    double ys = niceStep(ymax, 5); ymax = std::ceil(ymax * 1.08 / ys) * ys;
    double xs = niceStep(xmax - xmin, 8);
    auto X = [&](double x) { return plot.left() + (x - xmin) / (xmax - xmin) * plot.width(); };
    auto Y = [&](double y) { return plot.bottom() - (y - ymin) / (ymax - ymin) * plot.height(); };

    // grid + axis labels
    for (double y = 0; y <= ymax + 1e-12; y += ys) {
        p.setPen(QPen(Theme::border(), 1, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), Y(y)), QPointF(plot.right(), Y(y)));
        p.setPen(Theme::muted());
        p.drawText(QRectF(0, Y(y) - 8, plot.left() - 8, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(y, 'g', 4));
    }
    for (double x = std::ceil(xmin / xs) * xs; x <= xmax + 1e-12; x += xs) {
        p.setPen(QPen(Theme::border(), 1, Qt::DotLine));
        p.drawLine(QPointF(X(x), plot.top()), QPointF(X(x), plot.bottom()));
        p.setPen(Theme::muted());
        p.drawText(QRectF(X(x) - 30, plot.bottom() + 4, 60, 16), Qt::AlignCenter, QString::number(x, 'g', 4));
    }
    p.setPen(QPen(Theme::muted(), 1.5));
    p.drawLine(plot.bottomLeft(), plot.bottomRight());
    p.drawLine(plot.bottomLeft(), plot.topLeft());
    p.setPen(Theme::text());
    p.drawText(QRectF(plot.left(), plot.bottom() + 22, plot.width(), 18), Qt::AlignCenter, m_x);
    p.save();
    p.translate(16, plot.center().y()); p.rotate(-90);
    p.drawText(QRectF(-plot.height() / 2, -10, plot.height(), 20), Qt::AlignCenter, m_y);
    p.restore();

    // series
    for (int s = 0; s < m_data.size(); s++) {
        QColor c = Theme::series(s);
        QPainterPath path;
        for (int i = 0; i < m_data[s].size(); i++) {
            QPointF q(X(m_data[s][i].x()), Y(m_data[s][i].y()));
            if (i == 0) path.moveTo(q); else path.lineTo(q);
        }
        p.setPen(QPen(c, 2.5)); p.setBrush(Qt::NoBrush); p.drawPath(path);
        p.setBrush(c);
        for (auto &pt : m_data[s]) p.drawEllipse(QPointF(X(pt.x()), Y(pt.y())), 4, 4);
    }
    // legend
    double lx = plot.left() + 10, ly = plot.top() + 6;
    for (int s = 0; s < m_names.size(); s++) {
        p.setPen(Qt::NoPen); p.setBrush(Theme::series(s));
        p.drawRoundedRect(QRectF(lx, ly + s * 20, 14, 14), 3, 3);
        p.setPen(Theme::text());
        p.drawText(QPointF(lx + 20, ly + s * 20 + 12), m_names[s]);
    }
    // hover tooltip: nearest point
    if (m_mouse.x() >= 0) {
        double best = 1e9; QPointF bp; int bs = -1;
        for (int s = 0; s < m_data.size(); s++) for (auto &pt : m_data[s]) {
            double d = std::hypot(X(pt.x()) - m_mouse.x(), Y(pt.y()) - m_mouse.y());
            if (d < best) { best = d; bp = pt; bs = s; }
        }
        if (bs >= 0 && best < 30) {
            QString t = QString("%1\nx = %2\ny = %3").arg(bs < m_names.size() ? m_names[bs] : "").arg(bp.x()).arg(bp.y(), 0, 'g', 5);
            QRectF box(X(bp.x()) + 10, Y(bp.y()) - 50, 150, 52);
            if (box.right() > width()) box.moveRight(X(bp.x()) - 10);
            p.setPen(Theme::series(bs)); p.setBrush(Theme::bg());
            p.drawRoundedRect(box, 6, 6);
            p.setPen(Theme::text());
            p.drawText(box.adjusted(8, 4, -4, -4), Qt::AlignLeft | Qt::AlignVCenter, t);
        }
    }
}
