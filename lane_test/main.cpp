#include "widget.h"
#include <QApplication>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    // Disable libv4l2 to avoid "Broken pipe" errors on i.MX CSI drivers.
    // Using setenv (C standard) instead of qputenv for better compatibility.
    setenv("OPENCV_VIDEOIO_V4L2_USE_LIBV4L", "0", 1);

    QApplication a(argc, argv);
    Widget w;
    w.show();
    return a.exec();
}
