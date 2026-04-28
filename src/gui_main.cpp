#include "gui_main_window.h"

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    GuiMainWindow window;
    window.show();
    return app.exec();
}
