#include "subtitleview.h"
#include <QDebug>
#include <QApplication>
#include <QScreen>
#include <QtMath>

SubtitleView::SubtitleView(QWidget *parent)
    : QWidget(parent)
    , m_cnLabel(nullptr)
    , m_enLabel(nullptr)
    , m_layout(nullptr)
    , m_hideTimer(nullptr)
    , m_marginPx(50)
{
    // Set window properties for overlay
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    
    // Set up layout
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(20, 20, 20, 20);
    m_layout->setSpacing(10);
    
    // Create CN label
    m_cnLabel = new QLabel(this);
    m_cnLabel->setAlignment(Qt::AlignCenter);
    m_cnLabel->setWordWrap(true);
    m_cnLabel->hide();
    
    // Create EN label
    m_enLabel = new QLabel(this);
    m_enLabel->setAlignment(Qt::AlignCenter);
    m_enLabel->setWordWrap(true);
    m_enLabel->hide();
    
    m_layout->addWidget(m_cnLabel);
    m_layout->addWidget(m_enLabel);
    
    // Create hide timer
    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, &SubtitleView::hideSubtitles);
    
    // Position at bottom center of screen
    resize(600, 200);
    hide();

    // Default appearance
    configureAppearance(18, 50);
}

SubtitleView::~SubtitleView()
{
}

void SubtitleView::configureAppearance(int fontPx, int marginPx)
{
    m_marginPx = marginPx > 0 ? marginPx : 50;

    int cnFont = qMax(12, fontPx);
    int enFont = qMax(10, fontPx - 2);

    m_cnLabel->setStyleSheet(
        QStringLiteral(
            "QLabel { "
            "background-color: rgba(0, 0, 0, 180); "
            "color: white; "
            "padding: 10px; "
            "border-radius: 5px; "
            "font-size: %1px; "
            "font-weight: bold; "
            "}")
            .arg(cnFont)
    );
    m_enLabel->setStyleSheet(
        QStringLiteral(
            "QLabel { "
            "background-color: rgba(0, 0, 0, 180); "
            "color: white; "
            "padding: 10px; "
            "border-radius: 5px; "
            "font-size: %1px; "
            "}")
            .arg(enFont)
    );
}

void SubtitleView::showSubtitles(const QString& cnText, const QString& enText, int durationMs)
{
    m_cnLabel->setText(cnText);
    m_enLabel->setText(enText);
    
    m_cnLabel->show();
    m_enLabel->show();
    show();
    
    // Position at bottom center
    if (parentWidget()) {
        QRect parentRect = parentWidget()->geometry();
        move(parentRect.x() + parentRect.width() / 2 - width() / 2, 
             parentRect.y() + parentRect.height() - height() - m_marginPx);
    } else {
        // If no parent, center on primary screen
        QScreen *screen = QApplication::primaryScreen();
        if (screen) {
            QRect screenRect = screen->geometry();
            move(screenRect.x() + screenRect.width() / 2 - width() / 2, 
                 screenRect.y() + screenRect.height() - height() - m_marginPx);
        }
    }
    
    // Auto-hide after duration
    m_hideTimer->start(durationMs);
    
    qDebug() << "SubtitleView: Showing subtitles for" << durationMs << "ms";
}

void SubtitleView::hideSubtitles()
{
    m_cnLabel->hide();
    m_enLabel->hide();
    hide();
    qDebug() << "SubtitleView: Hiding subtitles";
}

