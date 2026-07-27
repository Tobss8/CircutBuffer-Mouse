#include <iostream>
#include "XD.h"

int main()
{
    if (!XD::TryInitDriver())
    {
        std::cout << "Driver couldn't load!\n";
        return 1;
    }

    std::cout << "Successful initialised\n";

    //Mouse 100 Pixel to the right
    XD::MouseEvent(100, 0, ButtonFlags::None);

    //Leftclick
    XD::MouseEvent(0, 0, ButtonFlags::LeftButtonDown);
    XD::MouseEvent(0, 0, ButtonFlags::LeftButtonUp);

    //Mouse 50 Pixel down
    XD::MouseEvent(0, 50, ButtonFlags::None);

    XD::Shutdown();

    std::cout << "Done\n";
    return 0;
}