#include "Shapes.h"

#include <numbers>

namespace demo {

double Circle::area() const
{
    return std::numbers::pi * m_radius * m_radius;
}

std::vector<std::unique_ptr<Shape>> makeScene()
{
    std::vector<std::unique_ptr<Shape>> scene;
    scene.push_back(std::make_unique<Circle>(1.5));
    scene.push_back(std::make_unique<Rect>(3.0, 4.0));
    scene.push_back(std::make_unique<Circle>(0.5));
    return scene;
}

} // namespace demo
