// Demo.cpp : This file contains the 'main' function. Program execution begins and ends there.
//

#include <iostream>
#include <iomanip>
#include "Shapes.h"

int main(int argc, char *argv[])
{
    const auto scene = demo::makeScene();
    double total = 0.0;

    for (const auto &shape : scene) {
        const double a = shape->area();
        total += a;
        std::cout << std::setw(10) << shape->name() << ": " << a << '\n';
    }

    // TODO: read shapes from a file given in argv[1]
    std::cout << "Total area: " << total << std::endl;
    return 0;
}
