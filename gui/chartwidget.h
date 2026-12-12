// Small line chart drawn with QPainter (no Qt Charts dependency)
#pragma once
#include <QWidget>
#include <QVector>
#include <QPointF>

class ChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit ChartWidget(QWidget *parent = nullptr);
    void setTitles(const QString &title, const QString &x, const QString &y);
    void setSeriesNames(const QStringList &names);
    void addPoint(int series, double x, double y);
    void clear();
    QVector<QVector<QPointF>> data() const { return m_data; }
    QStringList seriesNames() const { return m_names; }
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    QString m_title, m_x, m_y;
    QStringList m_names;
    QVector<QVector<QPointF>> m_data;
    QPoint m_mouse{-1, -1};
};
