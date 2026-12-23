#include "app/application.h"
#include "windows/mainwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    setUpApplication();
    launchMainWindow(app.arguments());
    return app.exec();
}
