#ifndef SUBTITLEVIEW_H
#define SUBTITLEVIEW_H

#include <QWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QTimer>

class SubtitleView : public QWidget
{
    Q_OBJECT

public:
    explicit SubtitleView(QWidget *parent = nullptr);
    ~SubtitleView();

    void configureAppearance(int fontPx, int marginPx);

public slots:
    void showSubtitles(const QString& cnText, const QString& enText, int durationMs);
    void hideSubtitles();

private:
    QLabel *m_cnLabel;
    QLabel *m_enLabel;
    QVBoxLayout *m_layout;
    QTimer *m_hideTimer;
    int m_marginPx = 50;
};

#endif // SUBTITLEVIEW_H

