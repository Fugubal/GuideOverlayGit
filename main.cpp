#include "overlaywindow.h"

#include <QApplication>
#include <QDebug>
#include <QStringList>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    
    // Parse CLI arguments for screen selection
    int screenIndex = 0; // Default to primary screen (0)
    
    QStringList args = a.arguments();
    for (int i = 0; i < args.size(); ++i) {
        if (args[i].startsWith("--screen=")) {
            QString value = args[i].mid(9); // Skip "--screen="
            bool ok;
            int index = value.toInt(&ok);
            if (ok && index >= 0) {
                screenIndex = index;
                qDebug() << "Screen index set to:" << screenIndex;
            } else {
                qWarning() << "Invalid screen index:" << value << ", using default (0)";
            }
        }
    }
    
    OverlayWindow w(screenIndex);
    w.show();
    return a.exec();
}
