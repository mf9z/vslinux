#pragma once

#include <memory>
#include <string>
#include <vector>

namespace demo {

/// Base class for everything that can be drawn.
class Shape
{
public:
    virtual ~Shape() = default;
    virtual double area() const = 0;
    virtual std::string name() const = 0;
};

class Circle : public Shape
{
public:
    explicit Circle(double r) : m_radius(r) {}
    double area() const override;
    std::string name() const override { return "circle"; }

private:
    double m_radius;
};

class Rect : public Shape
{
public:
    Rect(double w, double h) : m_w(w), m_h(h) {}
    double area() const override { return m_w * m_h; }
    std::string name() const override { return "rectangle"; }

private:
    double m_w, m_h;
};

std::vector<std::unique_ptr<Shape>> makeScene();

} // namespace demo
